/* nbt_carplay: iAP2 LocationInformation NMEA ($GPGGA / $GPRMC / $PASCD) formatting & telemetry reader.
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Opt-in until car telemetry is verified on the target NBT: enabled only when
 * /var/opt/hmi/data/rw/NbtAndroidAutoRT/carplay.loc exists or NBT_CP_LOC=1.
 */
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "cp_loc.h"

#define LOC_FLAG_FILE  "/var/opt/hmi/data/rw/NbtAndroidAutoRT/carplay.loc"
#define LOC_SPD_FILE   "/var/opt/hmi/data/rw/NbtAndroidAutoRT/carplay.spd"
#define LOC_GPS_FILE   "/var/opt/hmi/data/rw/NbtAndroidAutoRT/carplay.gps"
#define LOC_UBX_FLAG   "/var/opt/hmi/data/rw/NbtAndroidAutoRT/carplay.loc.ubx"
#define LOC_WGS84_FLAG "/var/opt/hmi/data/rw/NbtAndroidAutoRT/carplay.loc.wgs84"
#define LOC_CDS_GPS_PATH "/fs/ram3/nbt-car-gps"
#define LOC_CN_ENCODER "/opt/nav/asn/bin/chineseGPS_Encoding"

int loc_spd_enabled(void)
{
    const char* env = getenv("NBT_CP_LOC_SPD");
    if (env)
        return atoi(env) != 0;
    env = getenv("NBT_CP_LOC");
    if (env)
        return atoi(env) != 0;
    return access(LOC_SPD_FILE, F_OK) == 0 || access(LOC_FLAG_FILE, F_OK) == 0;
}

int loc_gps_enabled(void)
{
    const char* env = getenv("NBT_CP_LOC_GPS");
    if (env)
        return atoi(env) != 0;
    env = getenv("NBT_CP_LOC");
    if (env)
        return atoi(env) != 0;
    return access(LOC_GPS_FILE, F_OK) == 0 || access(LOC_FLAG_FILE, F_OK) == 0;
}

int loc_enabled(void)
{
    return loc_spd_enabled() || loc_gps_enabled();
}

unsigned char loc_nmea_checksum(const char* body)
{
    unsigned char cs = 0;
    for (; *body; ++body)
        cs ^= (unsigned char)*body;
    return cs;
}

static void deg_to_nmea(double deg, int is_lon, char* out, size_t size, char* hemi)
{
    const int neg = deg < 0.0;
    const double a = neg ? -deg : deg;
    const int d = (int)floor(a);
    const double m = (a - (double)d) * 60.0;
    *hemi = is_lon ? (neg ? 'W' : 'E') : (neg ? 'S' : 'N');
    if (is_lon)
        snprintf(out, size, "%03d%08.5f", d, m);
    else
        snprintf(out, size, "%02d%08.5f", d, m);
}

static int64_t loc_mono_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);
}

static void utc_parts(int64_t utc_ms, struct tm* out_tm, int* out_ms)
{
    time_t sec;
    int ms;
    if (utc_ms > 0) {
        sec = (time_t)(utc_ms / 1000);
        ms = (int)(utc_ms % 1000);
    } else {
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        sec = ts.tv_sec;
        ms = (int)(ts.tv_nsec / 1000000);
    }
    gmtime_r(&sec, out_tm);
    *out_ms = ms;
}

int loc_format_gpgga(const struct cp_loc_sample* s, char* out, size_t size)
{
    struct tm tm;
    int ms = 0;
    char lat[24], lon[24], body[160];
    char ns = 'N', ew = 'E';
    int n;
    if (!s || !out || size < 32)
        return -1;
    utc_parts(s->gps_utc_ms, &tm, &ms);
    if ((s->flags & CP_LOC_F_GPS) && s->fix_quality > 0) {
        const float hdop = s->hdop > 0.0f ? s->hdop : 1.0f;
        const unsigned sats = s->sats;
        deg_to_nmea(s->lat_deg, 0, lat, sizeof(lat), &ns);
        deg_to_nmea(s->lon_deg, 1, lon, sizeof(lon), &ew);
        n = snprintf(body, sizeof(body),
                     "GPGGA,%02d%02d%02d.%03d,%s,%c,%s,%c,%u,%02u,%.1f,%.1f,M,0.0,M,,",
                     tm.tm_hour, tm.tm_min, tm.tm_sec, ms, lat, ns, lon, ew,
                     (unsigned)s->fix_quality, sats, (double)hdop, s->alt_m);
    } else {
        n = snprintf(body, sizeof(body),
                     "GPGGA,%02d%02d%02d.%03d,,,,,0,00,,,M,,M,,",
                     tm.tm_hour, tm.tm_min, tm.tm_sec, ms);
    }
    if (n <= 0 || n >= (int)sizeof(body))
        return -1;
    n = snprintf(out, size, "$%s*%02X\r\n", body, (unsigned)loc_nmea_checksum(body));
    return (n > 0 && (size_t)n < size) ? n : -1;
}

int loc_format_gprmc(const struct cp_loc_sample* s, char* out, size_t size)
{
    struct tm tm;
    int ms = 0;
    char lat[24], lon[24], body[160];
    char ns = 'N', ew = 'E';
    int n;
    if (!s || !out || size < 32)
        return -1;
    utc_parts(s->gps_utc_ms, &tm, &ms);
    if ((s->flags & CP_LOC_F_GPS) && s->fix_quality > 0) {
        const double knots = (s->gps_speed_mps >= 0.0 ? s->gps_speed_mps : 0.0) * 1.9438444924406;
        double course = fmod(s->heading_deg, 360.0);
        if (course < 0.0)
            course += 360.0;
        deg_to_nmea(s->lat_deg, 0, lat, sizeof(lat), &ns);
        deg_to_nmea(s->lon_deg, 1, lon, sizeof(lon), &ew);
        n = snprintf(body, sizeof(body),
                     "GPRMC,%02d%02d%02d.%03d,A,%s,%c,%s,%c,%.2f,%.1f,%02d%02d%02d,,,A",
                     tm.tm_hour, tm.tm_min, tm.tm_sec, ms, lat, ns, lon, ew, knots, course,
                     tm.tm_mday, tm.tm_mon + 1, (tm.tm_year + 1900) % 100);
    } else {
        n = snprintf(body, sizeof(body),
                     "GPRMC,%02d%02d%02d.%03d,V,,,,,,,%02d%02d%02d,,,N",
                     tm.tm_hour, tm.tm_min, tm.tm_sec, ms,
                     tm.tm_mday, tm.tm_mon + 1, (tm.tm_year + 1900) % 100);
    }
    if (n <= 0 || n >= (int)sizeof(body))
        return -1;
    n = snprintf(out, size, "$%s*%02X\r\n", body, (unsigned)loc_nmea_checksum(body));
    return (n > 0 && (size_t)n < size) ? n : -1;
}

static char pascd_gear(char g, double speed_mps)
{
    if (g == 'R')
        return 'R';
    if (speed_mps > 0.25)
        return 'D';
    switch (g) {
    case 'P':
    case 'N':
    case 'D':
        return g;
    default:
        return 'P';
    }
}

/* Format Apple iAP2 VehicleSpeedData ($PASCD):
 *   $PASCD,<ts_sec>,C,<gear>,<slip>,<count>,<dt0>,<spd0>[,<dt1>,<spd1>...]*<CS>\r\n
 * Where <ts_sec> wraps at 86400.000 s, sensor type 'C' = combined wheel speed,
 * <gear> in {P,R,N,D}, <slip> = 0, time offset has 2 decimal places, and speed has 3 decimal places (m/s).
 * If speeds_mps is NULL or count == 0, emits one sample using s->speed_mps at offset 0.00. */
int loc_format_pascd(const struct cp_loc_sample* s, double mono_sec, const double* dt_offsets,
                     const double* speeds_mps, unsigned count, char* out, size_t size)
{
    char body[256];
    double ts = fmod(mono_sec, 86400.0);
    unsigned i;
    int at, n;
    if (!s || !out || size < 32)
        return -1;
    if (ts < 0.0)
        ts += 86400.0;
    if (!speeds_mps || count == 0) {
        const double spd = s->speed_mps >= 0.0 ? s->speed_mps : 0.0;
        at = snprintf(body, sizeof(body), "PASCD,%.3f,C,%c,0,1,0.00,%.3f",
                      ts, pascd_gear(s->gear, spd), spd);
    } else {
        double max_spd = 0.0;
        if (count > 10)
            count = 10;
        for (i = 0; i < count; ++i)
            if (speeds_mps[i] > max_spd)
                max_spd = speeds_mps[i];
        at = snprintf(body, sizeof(body), "PASCD,%.3f,C,%c,0,%u",
                      ts, pascd_gear(s->gear, max_spd), count);
        for (i = 0; i < count && at > 0 && at < (int)sizeof(body); ++i) {
            const double dt = dt_offsets ? dt_offsets[i] : 0.0;
            const double spd = speeds_mps[i] >= 0.0 ? speeds_mps[i] : 0.0;
            at += snprintf(body + at, sizeof(body) - (size_t)at, ",%.2f,%.3f", dt, spd);
        }
    }
    if (at <= 0 || at >= (int)sizeof(body))
        return -1;
    n = snprintf(out, size, "$%s*%02X\r\n", body, (unsigned)loc_nmea_checksum(body));
    return (n > 0 && (size_t)n < size) ? n : -1;
}

/* Parse iAP2 StartLocationInformation (0xFFFA) presence parameters into CP_LOC_REQ_* mask.
 * In iAP2, params 0..6 correspond to GPGGA, GPRMC, GPGSV, PASCD, PAGCD, PAACD, GPHDT.
 * (Some iOS versions send 1..7 shifted by component ID at param 0; handled defensively: if param 0
 * has length 2, treat it as ComponentIdentifier and shift sentence IDs by 1.) */
unsigned loc_parse_start(const unsigned char* p, unsigned n)
{
    unsigned at = 0, mask = 0;
    int has_comp_id = 0;
    while (at + 4 <= n) {
        const unsigned pl = ((unsigned)p[at] << 8) | p[at + 1];
        const unsigned id = ((unsigned)p[at + 2] << 8) | p[at + 3];
        if (pl < 4 || at + pl > n)
            break;
        if (id == 0 && pl == 6)
            has_comp_id = 1;
        at += pl;
    }
    at = 0;
    while (at + 4 <= n) {
        const unsigned pl = ((unsigned)p[at] << 8) | p[at + 1];
        const unsigned id = ((unsigned)p[at + 2] << 8) | p[at + 3];
        if (pl < 4 || at + pl > n)
            break;
        if (has_comp_id) {
            if (id >= 1 && id <= 7)
                mask |= 1u << (id - 1);
        } else {
            if (id <= 6)
                mask |= 1u << id;
        }
        at += pl;
    }
    return mask ? mask : (CP_LOC_REQ_GPGGA | CP_LOC_REQ_GPRMC | CP_LOC_REQ_PASCD);
}

static int read_text_fallback(struct cp_loc_sample* out)
{
    FILE* f = fopen(CP_LOC_TEXT_PATH, "r");
    char line[128];
    if (!f)
        return 0;
    memset(out, 0, sizeof(*out));
    out->magic = CP_LOC_MAGIC;
    out->version = CP_LOC_VERSION;
    out->gear = 'U';
    out->hdop = 1.0f;
    out->sats = 8;
    while (fgets(line, sizeof(line), f)) {
        if (!strncmp(line, "lat=", 4)) {
            out->lat_deg = atof(line + 4);
            out->flags |= CP_LOC_F_GPS;
            out->fix_quality = 1;
        } else if (!strncmp(line, "lon=", 4)) {
            out->lon_deg = atof(line + 4);
        } else if (!strncmp(line, "alt=", 4)) {
            out->alt_m = atof(line + 4);
        } else if (!strncmp(line, "heading=", 8)) {
            out->heading_deg = atof(line + 8);
        } else if (!strncmp(line, "gps_speed=", 10)) {
            out->gps_speed_mps = atof(line + 10);
        } else if (!strncmp(line, "speed=", 6)) {
            out->speed_mps = atof(line + 6);
            out->flags |= CP_LOC_F_SPEED;
        } else if (!strncmp(line, "gear=", 5) && line[5]) {
            out->gear = line[5];
        } else if (!strncmp(line, "sats=", 5)) {
            out->sats = (uint8_t)atoi(line + 5);
        } else if (!strncmp(line, "hdop=", 5)) {
            out->hdop = (float)atof(line + 5);
        } else if (!strncmp(line, "fix=", 4)) {
            out->fix_quality = (uint8_t)atoi(line + 4);
        }
    }
    fclose(f);
    return out->flags != 0;
}

static uint16_t u16le(const unsigned char* p)
{
    return (uint16_t)((unsigned)p[0] | ((unsigned)p[1] << 8));
}

static uint32_t u32le(const unsigned char* p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int32_t i32le(const unsigned char* p)
{
    return (int32_t)u32le(p);
}

/* Portable UTC calendar -> Unix epoch seconds (Howard Hinnant's civil-from-days; QNX 6.5 has no timegm). */
static int64_t utc_to_epoch_ms(int y, int m, int d, int hh, int mm, int ss)
{
    int era, yoe, doy, doe;
    int64_t days;
    if (y < 2000 || y > 2100 || m < 1 || m > 12 || d < 1 || d > 31)
        return 0;
    y -= (m <= 2);
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = y - era * 400;
    doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    days = (int64_t)era * 146097 + (int64_t)doe - 719468;
    return ((days * 86400 + hh * 3600 + mm * 60 + ss)) * 1000LL;
}

void loc_ubx_init(struct loc_ubx_parser* p)
{
    if (p)
        memset(p, 0, sizeof(*p));
}

static int apply_ubx_frame(struct loc_ubx_parser* p, struct cp_loc_sample* out)
{
    const unsigned char cls = p->cls, id = p->id;
    const unsigned char* pl = p->buf;
    const unsigned len = p->len;
    if (cls != 0x01 || !out)
        return 0;
    if (id == 0x06 && len >= 52) {              /* NAV-SOL: fix type, gpsFixOK flag, accuracy & satellite count */
        const unsigned fix = pl[10];
        const unsigned flags = pl[11];
        const uint32_t pacc_cm = u32le(pl + 24);
        const unsigned sv = pl[47];
        p->sol_seen = 1;
        p->sol_ok = (fix >= 2 && fix <= 4 && (flags & 0x01u) && sv >= 4 && pacc_cm <= 10000u) ? 1u : 0u;
        out->sats = (uint8_t)sv;
        if (!p->sol_ok) {
            out->fix_quality = 0;
            out->hdop = 0.0f;
            out->flags &= ~CP_LOC_F_GPS;
        }
        return 1;
    }
    if (id == 0x02 && len >= 28) {              /* NAV-POSLLH: WGS-84 lon/lat/hMSL + hAcc */
        const double lon = (double)i32le(pl + 4) * 1e-7;
        const double lat = (double)i32le(pl + 8) * 1e-7;
        const double alt = (double)i32le(pl + 16) / 1000.0;
        const uint32_t hacc_mm = u32le(pl + 20);
        const int coords_ok = (lat != 0.0 || lon != 0.0) && lat >= -90.0 && lat <= 90.0 && lon >= -180.0 && lon <= 180.0;
        const int hdop_ok = (out->hdop <= 0.0f || out->hdop <= 6.0f);
        p->hacc_mm = hacc_mm;
        /* Never resurrect fix_quality=1 when NAV-SOL reports no fix, or when multipath hAcc exceeds 45 m. */
        if ((!p->sol_seen || p->sol_ok) && coords_ok && hdop_ok && hacc_mm > 0 && hacc_mm <= 45000u) {
            out->lon_deg = lon;
            out->lat_deg = lat;
            out->alt_m = alt;
            out->fix_quality = 1;
            out->flags |= CP_LOC_F_GPS;
            p->last_fix_mono_ms = loc_mono_ms();
        } else {
            out->fix_quality = 0;
            out->flags &= ~CP_LOC_F_GPS;
        }
        return 1;
    }
    if (id == 0x04 && len >= 18) {              /* NAV-DOP: hDOP */
        const unsigned hd = u16le(pl + 12);
        if (hd > 0) {
            out->hdop = (float)hd / 100.0f;
            if (out->hdop > 6.0f) {
                out->fix_quality = 0;
                out->flags &= ~CP_LOC_F_GPS;
            }
        }
        return 1;
    }
    if (id == 0x12 && len >= 36) {              /* NAV-VELNED: ground speed & heading */
        const double gspd = (double)u32le(pl + 20) / 100.0;
        const double head = (double)i32le(pl + 24) * 1e-5;
        const double sacc = (double)u32le(pl + 28) / 100.0;
        if ((!p->sol_seen || p->sol_ok) && sacc <= 5.0) {
            out->gps_speed_mps = gspd;
            if (gspd >= 0.8)
                out->heading_deg = head;
        }
        return 1;
    }
    if (id == 0x21 && len >= 20) {              /* NAV-TIMEUTC */
        if (pl[19] & 0x04u) {
            const int64_t base_ms = utc_to_epoch_ms((int)u16le(pl + 12), pl[14], pl[15], pl[16], pl[17], pl[18]);
            const int32_t nano = i32le(pl + 8);
            if (base_ms > 0) {
                const int64_t ms = base_ms + (int64_t)(nano / 1000000);
                out->gps_utc_ms = ms;
                p->utc_offset_ms = ms - loc_mono_ms();
                p->have_utc_offset = 1;
            }
        }
        return 1;
    }
    return 0;
}

int loc_ubx_feed(struct loc_ubx_parser* p, unsigned char b, struct cp_loc_sample* out)
{
    if (!p)
        return 0;
    switch (p->state) {
    case 0:
        if (b == 0xb5u)
            p->state = 1;
        return 0;
    case 1:
        p->state = (b == 0x62u) ? 2u : (b == 0xb5u ? 1u : 0u);
        return 0;
    case 2:
        p->cls = b;
        p->ck_a = b;
        p->ck_b = b;
        p->state = 3;
        return 0;
    case 3:
        p->id = b;
        p->ck_a = (unsigned char)(p->ck_a + b);
        p->ck_b = (unsigned char)(p->ck_b + p->ck_a);
        p->state = 4;
        return 0;
    case 4:
        p->len = b;
        p->ck_a = (unsigned char)(p->ck_a + b);
        p->ck_b = (unsigned char)(p->ck_b + p->ck_a);
        p->state = 5;
        return 0;
    case 5:
        p->len |= (unsigned)b << 8;
        p->ck_a = (unsigned char)(p->ck_a + b);
        p->ck_b = (unsigned char)(p->ck_b + p->ck_a);
        p->pos = 0;
        if (p->len > 1024) {
            p->state = 0;
            return 0;
        }
        p->state = (p->len == 0) ? 7u : 6u;
        return 0;
    case 6:
        if (p->pos < sizeof(p->buf))
            p->buf[p->pos] = b;
        p->pos++;
        p->ck_a = (unsigned char)(p->ck_a + b);
        p->ck_b = (unsigned char)(p->ck_b + p->ck_a);
        if (p->pos >= p->len)
            p->state = 7;
        return 0;
    case 7:
        p->rx_a = b;
        p->state = 8;
        return 0;
    case 8:
        p->state = 0;
        if (p->rx_a == p->ck_a && b == p->ck_b && p->len <= sizeof(p->buf))
            return apply_ubx_frame(p, out);
        return 0;
    default:
        p->state = 0;
        return 0;
    }
}

/* Live /dev/nav/gps reader thread (starts lazily once when carplay.loc is active). */
static pthread_mutex_t g_live_mx = PTHREAD_MUTEX_INITIALIZER;
static struct cp_loc_sample g_live_sample;
static struct loc_ubx_parser g_live_ubx;
static int g_live_started;

static void* nav_gps_thread(void* arg)
{
    unsigned char buf[512];
    (void)arg;
    for (;;) {
        int fd = open("/dev/nav/gps", O_RDONLY | O_NONBLOCK);
        if (fd < 0) {
            sleep(2);
            continue;
        }
        for (;;) {
            fd_set rfds;
            struct timeval tv;
            int rc;
            FD_ZERO(&rfds);
            FD_SET(fd, &rfds);
            tv.tv_sec = 1;
            tv.tv_usec = 0;
            rc = select(fd + 1, &rfds, 0, 0, &tv);
            if (rc < 0) {
                if (errno == EINTR)
                    continue;
                break;
            }
            if (rc == 0)
                continue;
            {
                ssize_t n = read(fd, buf, sizeof(buf));
                ssize_t i;
                if (n < 0) {
                    if (errno == EAGAIN || errno == EINTR)
                        continue;
                    break;
                }
                if (n == 0)
                    break;
                pthread_mutex_lock(&g_live_mx);
                for (i = 0; i < n; ++i)
                    loc_ubx_feed(&g_live_ubx, buf[i], &g_live_sample);
                pthread_mutex_unlock(&g_live_mx);
            }
        }
        close(fd);
        usleep(250000);
    }
    return 0;
}

static void ensure_nav_gps_thread(void)
{
    pthread_t th;
    pthread_mutex_lock(&g_live_mx);
    if (!g_live_started) {
        g_live_started = 1;
        memset(&g_live_sample, 0, sizeof(g_live_sample));
        loc_ubx_init(&g_live_ubx);
        g_live_sample.magic = CP_LOC_MAGIC;
        g_live_sample.version = CP_LOC_VERSION;
        g_live_sample.gear = 'P';
        g_live_sample.hdop = 1.0f;
        if (access("/dev/nav/gps", R_OK) == 0 && pthread_create(&th, 0, nav_gps_thread, 0) == 0)
            pthread_detach(th);
    }
    pthread_mutex_unlock(&g_live_mx);
}

static void read_car_speed_and_gear(struct cp_loc_sample* out)
{
    char buf[2048];
    int fd, have_trip = 0, have_gear = 0;
    ssize_t n;
    /* /fs/ram3/nbt-aa-trip: "driving.speedActual {"speedActual":42}" (km/h -> m/s) */
    fd = open("/fs/ram3/nbt-aa-trip", O_RDONLY);
    if (fd >= 0) {
        have_trip = 1;
        n = read(fd, buf, sizeof(buf) - 1);
        close(fd);
        if (n > 0) {
            const char* p;
            buf[n] = '\0';
            p = strstr(buf, "\"speedActual\":");
            if (p) {
                double kmh = atof(p + 14);
                if (kmh >= 0.0 && kmh < 350.0) {
                    out->speed_mps = kmh / 3.6;
                    out->flags |= CP_LOC_F_SPEED;
                }
            }
        }
    }
    /* /fs/ram3/nbt-aa-gear: '{"gear":3}' (BMW CDS: 1=N, 2=R, 3/15=P, 4..14=D/S/M) */
    fd = open("/fs/ram3/nbt-aa-gear", O_RDONLY);
    if (fd >= 0) {
        have_gear = 1;
        n = read(fd, buf, sizeof(buf) - 1);
        close(fd);
        if (n > 0) {
            const char* p;
            buf[n] = '\0';
            p = strstr(buf, "\"gear\":");
            if (p) {
                int g = atoi(p + 7);
                if (g == 1)
                    out->gear = 'N';
                else if (g == 2)
                    out->gear = 'R';
                else if (g == 3 || g == 15)
                    out->gear = 'P';
                else if (g >= 4 && g <= 14)
                    out->gear = 'D';
            }
        }
    }
    /* If car is stationary since boot before first speedActual change, report 0.0 m/s cleanly. */
    if (!(out->flags & CP_LOC_F_SPEED) && (have_trip || have_gear)) {
        out->speed_mps = 0.0;
        out->flags |= CP_LOC_F_SPEED;
    }
    /* Keep transmission state consistent with speed (never report P/U while driving forward). */
    out->gear = pascd_gear(out->gear, (out->flags & CP_LOC_F_SPEED) ? out->speed_mps : 0.0);
}

/* GCJ-02 <-> WGS-84 helpers for China-market NBT (opt/nav/asn/bin/chineseGPS_Encoding). */
static int in_china_bounds(double lat, double lon)
{
    return lat >= 0.8293 && lat <= 55.8271 && lon >= 72.004 && lon <= 137.8347;
}

static double gcj_transform_lat(double x, double y)
{
    const double pi = 3.14159265358979323846;
    double r = -100.0 + 2.0 * x + 3.0 * y + 0.2 * y * y + 0.1 * x * y + 0.2 * sqrt(fabs(x));
    r += (20.0 * sin(6.0 * x * pi) + 20.0 * sin(2.0 * x * pi)) * 2.0 / 3.0;
    r += (20.0 * sin(y * pi) + 40.0 * sin(y / 3.0 * pi)) * 2.0 / 3.0;
    r += (160.0 * sin(y / 12.0 * pi) + 320.0 * sin(y * pi / 30.0)) * 2.0 / 3.0;
    return r;
}

static double gcj_transform_lon(double x, double y)
{
    const double pi = 3.14159265358979323846;
    double r = 300.0 + x + 2.0 * y + 0.1 * x * x + 0.1 * x * y + 0.1 * sqrt(fabs(x));
    r += (20.0 * sin(6.0 * x * pi) + 20.0 * sin(2.0 * x * pi)) * 2.0 / 3.0;
    r += (20.0 * sin(x * pi) + 40.0 * sin(x / 3.0 * pi)) * 2.0 / 3.0;
    r += (150.0 * sin(x / 12.0 * pi) + 300.0 * sin(x / 30.0 * pi)) * 2.0 / 3.0;
    return r;
}

static void wgs84_to_gcj02(double wgs_lat, double wgs_lon, double* gcj_lat, double* gcj_lon)
{
    const double pi = 3.14159265358979323846;
    const double a = 6378245.0;
    const double ee = 0.00669342162296594323;
    if (!in_china_bounds(wgs_lat, wgs_lon)) {
        *gcj_lat = wgs_lat;
        *gcj_lon = wgs_lon;
        return;
    }
    {
        double dlat = gcj_transform_lat(wgs_lon - 105.0, wgs_lat - 35.0);
        double dlon = gcj_transform_lon(wgs_lon - 105.0, wgs_lat - 35.0);
        const double rad = wgs_lat / 180.0 * pi;
        const double s = sin(rad);
        const double magic = 1.0 - ee * s * s;
        const double sm = sqrt(magic);
        dlat = (dlat * 180.0) / ((a * (1.0 - ee)) / (magic * sm) * pi);
        dlon = (dlon * 180.0) / (a / sm * cos(rad) * pi);
        *gcj_lat = wgs_lat + dlat;
        *gcj_lon = wgs_lon + dlon;
    }
}

void loc_gcj02_to_wgs84(double gcj_lat, double gcj_lon, double* wgs_lat, double* wgs_lon)
{
    double lat = gcj_lat, lon = gcj_lon;
    int iter;
    if (!wgs_lat || !wgs_lon)
        return;
    if (!in_china_bounds(gcj_lat, gcj_lon)) {
        *wgs_lat = gcj_lat;
        *wgs_lon = gcj_lon;
        return;
    }
    for (iter = 0; iter < 4; ++iter) {
        double glat, glon;
        wgs84_to_gcj02(lat, lon, &glat, &glon);
        lat -= (glat - gcj_lat);
        lon -= (glon - gcj_lon);
    }
    *wgs_lat = lat;
    *wgs_lon = lon;
}

static int cds_gps_is_gcj02(void)
{
    static int cached = -1;
    if (cached < 0) {
        const char* env = getenv("NBT_CP_LOC_GCJ02");
        if (env && env[0])
            cached = atoi(env) != 0 ? 1 : 0;
        else if (access(LOC_WGS84_FLAG, F_OK) == 0)
            cached = 0;
        else
            cached = access(LOC_CN_ENCODER, F_OK) == 0 ? 1 : 0;
    }
    return cached;
}

static int find_json_num(const char* text, const char* key, double* out)
{
    char pat[40];
    const char* p;
    snprintf(pat, sizeof(pat), "\"%s\":", key);
    p = strstr(text, pat);
    if (!p)
        return 0;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t')
        ++p;
    if ((*p < '0' || *p > '9') && *p != '-' && *p != '+')
        return 0;
    *out = atof(p);
    return 1;
}

int loc_parse_cds_gps(const char* text, int is_gcj02, struct cp_loc_sample* out)
{
    double lat = 0.0, lon = 0.0, alt = 0.0, hdg = 0.0, qual_d = -1.0;
    int qual = -1;
    if (!text || !out)
        return 0;
    if (!find_json_num(text, "latitude", &lat) || !find_json_num(text, "longitude", &lon))
        return 0;
    if ((lat == 0.0 && lon == 0.0) || lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0)
        return 0;
    if (find_json_num(text, "quality", &qual_d))
        qual = (int)qual_d;
    if (qual == 0) {
        out->fix_quality = 0;
        out->sats = 0;
        out->flags &= ~CP_LOC_F_GPS;
        return 1;
    }
    if (is_gcj02)
        loc_gcj02_to_wgs84(lat, lon, &lat, &lon);
    out->lat_deg = lat;
    out->lon_deg = lon;
    if (find_json_num(text, "altitude", &alt)) {
        /* BMW CDS GPSExtendedInfo.altitude is 16-bit signed encoded as unsigned (65530 = -6 m; 32768/65535 = invalid). */
        int ai = (int)alt;
        if (ai != 32768 && ai != 65535) {
            if (ai > 32767 && ai <= 65535)
                ai -= 65536;
            if (ai > -1000 && ai < 10000)
                out->alt_m = (double)ai;
        }
    }
    if (find_json_num(text, "heading", &hdg) && hdg >= 0.0 && hdg < 256.0) {
        /* Car-verified on F18 NBT: CDS GPSExtendedInfo.heading is an 8-bit BAM angle 0..255 (1 unit = 360/256 deg),
         * where 0=North and values count COUNTER-CLOCKWISE (wraps 3 <-> 254 across North; 64=W, 128=S, 192=E).
         * Convert to standard NMEA $GPRMC CLOCKWISE compass bearing 0..360 deg. */
        double cw = fmod((256.0 - hdg) * (360.0 / 256.0), 360.0);
        if (cw < 0.0)
            cw += 360.0;
        out->heading_deg = cw;
    }
    out->fix_quality = 1;
    /* Car-verified BMW CDS quality: 399 (0x18F) outdoors with 3D lock vs 35 (0x23) indoors/cached. */
    out->sats = (qual < 0 || (qual & 0x0c) == 0x0c) ? 8 : 4;
    out->hdop = (qual < 0 || (qual & 0x0c) == 0x0c) ? 2.0f : 4.5f;
    out->gps_utc_ms = 0; /* use NBT CLOCK_REALTIME UTC (synced by TimeMgr) */
    out->flags |= CP_LOC_F_GPS;
    return 1;
}

static int read_cds_gps(struct cp_loc_sample* out)
{
    char buf[1024];
    int fd;
    ssize_t n;
    fd = open(LOC_CDS_GPS_PATH, O_RDONLY);
    if (fd < 0)
        return 0;
    n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0)
        return 0;
    buf[n] = '\0';
    return loc_parse_cds_gps(buf, cds_gps_is_gcj02(), out);
}

int loc_read_sample(struct cp_loc_sample* out)
{
    int fd;
    const struct cp_loc_sample* shm;
    int tries;
    if (!out)
        return 0;
    /* 1. Manual text override (/fs/ram3/nbt-car-loc) for testing */
    if (read_text_fallback(out))
        return 1;
    /* 2. External shared-memory provider (/dev/shmem/nbt-car-loc) */
    fd = open(CP_LOC_SHM_PATH, O_RDONLY);
    if (fd >= 0) {
        struct stat st;
        if (fstat(fd, &st) == 0 && (size_t)st.st_size >= sizeof(*shm)) {
            shm = (const struct cp_loc_sample*)mmap(0, sizeof(*shm), PROT_READ, MAP_SHARED, fd, 0);
            if (shm != MAP_FAILED) {
                for (tries = 0; tries < 4; ++tries) {
                    const uint32_t s1 = shm->seq;
                    if (s1 & 1u)
                        continue;
                    memcpy(out, shm, sizeof(*out));
                    if (shm->seq == s1 && out->magic == CP_LOC_MAGIC && out->version == CP_LOC_VERSION) {
                        munmap((void*)shm, sizeof(*shm));
                        close(fd);
                        return out->flags != 0;
                    }
                }
                munmap((void*)shm, sizeof(*shm));
            }
        }
        close(fd);
    }
    /* 3. BMW HmiMain3D CDS fused GPS (/fs/ram3/nbt-car-gps, zero contention with /dev/nav/gps) + CDS speed & gear.
     * Note: /dev/nav/gps on QNX devc-navsens is single-consumer shared with NavigationPositioning; only open it if
     * explicitly forced via carplay.loc.ubx. */
    memset(out, 0, sizeof(*out));
    out->magic = CP_LOC_MAGIC;
    out->version = CP_LOC_VERSION;
    out->gear = 'P';
    out->hdop = 1.0f;
    if (access(LOC_UBX_FLAG, F_OK) == 0) {
        ensure_nav_gps_thread();
        {
            const int64_t now_m = loc_mono_ms();
            int have_utc;
            int64_t utc_off, last_fix;
            pthread_mutex_lock(&g_live_mx);
            memcpy(out, &g_live_sample, sizeof(*out));
            have_utc = g_live_ubx.have_utc_offset;
            utc_off = g_live_ubx.utc_offset_ms;
            last_fix = g_live_ubx.last_fix_mono_ms;
            pthread_mutex_unlock(&g_live_mx);
            out->gps_utc_ms = have_utc ? (now_m + utc_off) : 0;
            if (last_fix <= 0 || (now_m - last_fix) > 2500) {
                out->fix_quality = 0;
                out->flags &= ~CP_LOC_F_GPS;
            }
        }
        read_car_speed_and_gear(out);
        if (!(out->flags & CP_LOC_F_SPEED) && (out->flags & CP_LOC_F_GPS)) {
            out->speed_mps = out->gps_speed_mps;
            out->flags |= CP_LOC_F_SPEED;
        }
        return out->flags != 0;
    }
    read_cds_gps(out);
    read_car_speed_and_gear(out);
    if (out->flags & CP_LOC_F_SPEED)
        out->gps_speed_mps = out->speed_mps;
    return out->flags != 0;
}
