/* Host unit test for cp_loc.c (NMEA $GPGGA, $GPRMC, Apple $PASCD, and 0xFFFA parsing).
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Build & run on host:
 *   cc -std=gnu99 -Wall -Wextra -I. cp_loc.c test_loc_host.c -lm -o /tmp/tloc && /tmp/tloc
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "cp_loc.h"

static int g_n, g_fail;

static void check_eq(const char* name, const char* got, const char* want)
{
    ++g_n;
    if (!strcmp(got, want))
        return;
    ++g_fail;
    printf("FAIL %s\n  got : %s  want: %s", name, got, want);
}

static void check_u(const char* name, unsigned got, unsigned want)
{
    ++g_n;
    if (got == want)
        return;
    ++g_fail;
    printf("FAIL %s: got 0x%x, want 0x%x\n", name, got, want);
}

static int verify_nmea_cs(const char* sentence)
{
    const char* star = strchr(sentence, '*');
    unsigned expected = 0;
    char body[256];
    size_t len;
    if (!star || sentence[0] != '$')
        return 0;
    len = (size_t)(star - (sentence + 1));
    if (len >= sizeof(body))
        return 0;
    memcpy(body, sentence + 1, len);
    body[len] = 0;
    if (sscanf(star + 1, "%2X", &expected) != 1)
        return 0;
    return expected == (unsigned)loc_nmea_checksum(body);
}

int main(void)
{
    struct cp_loc_sample s;
    char buf[256];

    /* 1. Valid Shanghai coordinate: 31.2304 N, 121.4737 E, alt 12.5 m, 2026-12-04 12:34:56.500 UTC */
    memset(&s, 0, sizeof(s));
    s.flags = CP_LOC_F_GPS | CP_LOC_F_SPEED;
    s.fix_quality = 1;
    s.sats = 10;
    s.hdop = 0.9f;
    s.lat_deg = 31.2304;
    s.lon_deg = 121.4737;
    s.alt_m = 12.5;
    s.heading_deg = 135.2;
    s.gps_speed_mps = 10.0;
    s.speed_mps = 10.25;
    s.gear = 'D';
    /* 2026-12-04 12:34:56.500 UTC = 1796387696500 ms */
    s.gps_utc_ms = 1796387696500LL;

    loc_format_gpgga(&s, buf, sizeof(buf));
    check_u("gpgga cs valid", (unsigned)verify_nmea_cs(buf), 1);
    check_eq("gpgga shanghai", buf,
             "$GPGGA,123456.500,3113.82400,N,12128.42200,E,1,10,0.9,12.5,M,0.0,M,,*52\r\n");

    loc_format_gprmc(&s, buf, sizeof(buf));
    check_u("gprmc cs valid", (unsigned)verify_nmea_cs(buf), 1);
    check_eq("gprmc shanghai", buf,
             "$GPRMC,123456.500,A,3113.82400,N,12128.42200,E,19.44,135.2,041226,,,A*60\r\n");

    /* 2. Southern & Western hemisphere check (-33.8688, -151.2093) */
    s.lat_deg = -33.5;
    s.lon_deg = -151.25;
    loc_format_gpgga(&s, buf, sizeof(buf));
    check_u("gpgga sw cs", (unsigned)verify_nmea_cs(buf), 1);
    ++g_n;
    if (!strstr(buf, ",3330.00000,S,15115.00000,W,")) {
        ++g_fail;
        printf("FAIL gpgga sw hemi: %s", buf);
    }

    /* 3. Invalid GPS fix (tunnel) */
    s.fix_quality = 0;
    loc_format_gpgga(&s, buf, sizeof(buf));
    check_u("gpgga invalid cs", (unsigned)verify_nmea_cs(buf), 1);
    ++g_n;
    if (!strstr(buf, ",,,,,0,00,")) {
        ++g_fail;
        printf("FAIL gpgga invalid: %s", buf);
    }

    /* 4. $PASCD single sample & burst (AIS spec: %.2f offset, %.3f m/s speed, valid P/R/N/D gear) */
    loc_format_pascd(&s, 1000.125, 0, 0, 0, buf, sizeof(buf));
    check_u("pascd single cs", (unsigned)verify_nmea_cs(buf), 1);
    ++g_n;
    if (strncmp(buf, "$PASCD,1000.125,C,D,0,1,0.00,10.250*", 36) != 0) {
        ++g_fail;
        printf("FAIL pascd single: %s", buf);
    }

    /* Moving forward with unknown/park gear must clamp to D so iOS never rejects $PASCD */
    s.gear = 'P';
    loc_format_pascd(&s, 1000.500, 0, 0, 0, buf, sizeof(buf));
    check_u("pascd moving gear D", (unsigned)(strstr(buf, ",C,D,0,1,0.00,10.250*") != 0), 1);

    {
        const double dts[2] = {0.0, 0.1};
        const double spds[2] = {10.0, 10.5};
        s.gear = 'R';
        loc_format_pascd(&s, 86405.5, dts, spds, 2, buf, sizeof(buf));
        check_u("pascd burst cs", (unsigned)verify_nmea_cs(buf), 1);
        ++g_n;
        if (strncmp(buf, "$PASCD,5.500,C,R,0,2,0.00,10.000,0.10,10.500*", 45) != 0) {
            ++g_fail;
            printf("FAIL pascd burst: %s", buf);
        }
    }

    /* 5. UBX tunnel regression: NAV-SOL fix=0 followed by NAV-POSLLH must NOT resurrect fix_quality=1 */
    {
        struct loc_ubx_parser ubx;
        struct cp_loc_sample us;
        unsigned char sol[52], pos[28];
        unsigned char frame[80];
        unsigned i, ck_a, ck_b;
        loc_ubx_init(&ubx);
        memset(&us, 0, sizeof(us));
        /* NAV-SOL with fix=0, flags=0, sats=0 */
        memset(sol, 0, sizeof(sol));
        frame[0] = 0xb5; frame[1] = 0x62; frame[2] = 0x01; frame[3] = 0x06;
        frame[4] = 52; frame[5] = 0;
        memcpy(frame + 6, sol, 52);
        ck_a = ck_b = 0;
        for (i = 2; i < 58; ++i) { ck_a = (ck_a + frame[i]) & 0xff; ck_b = (ck_b + ck_a) & 0xff; }
        frame[58] = (unsigned char)ck_a; frame[59] = (unsigned char)ck_b;
        for (i = 0; i < 60; ++i) loc_ubx_feed(&ubx, frame[i], &us);

        /* NAV-POSLLH with non-zero cached coords and hAcc=5000mm */
        memset(pos, 0, sizeof(pos));
        pos[4] = 0x00; pos[5] = 0x10; pos[6] = 0x00; pos[7] = 0x44; /* lon */
        pos[8] = 0x00; pos[9] = 0x10; pos[10] = 0x00; pos[11] = 0x0d; /* lat */
        pos[20] = 0x88; pos[21] = 0x13; /* hAcc = 5000mm */
        frame[0] = 0xb5; frame[1] = 0x62; frame[2] = 0x01; frame[3] = 0x02;
        frame[4] = 28; frame[5] = 0;
        memcpy(frame + 6, pos, 28);
        ck_a = ck_b = 0;
        for (i = 2; i < 34; ++i) { ck_a = (ck_a + frame[i]) & 0xff; ck_b = (ck_b + ck_a) & 0xff; }
        frame[34] = (unsigned char)ck_a; frame[35] = (unsigned char)ck_b;
        for (i = 0; i < 36; ++i) loc_ubx_feed(&ubx, frame[i], &us);
        check_u("ubx tunnel no-fix kept", (unsigned)(us.fix_quality == 0 && !(us.flags & CP_LOC_F_GPS)), 1);

        /* Now NAV-SOL with valid 3D fix (fix=3, gpsFixOK=1, pAcc=800cm, sats=8) -> POSLLH accepted */
        sol[10] = 3; sol[11] = 0xdd; sol[24] = 0x20; sol[25] = 0x03; sol[47] = 8;
        frame[0] = 0xb5; frame[1] = 0x62; frame[2] = 0x01; frame[3] = 0x06;
        frame[4] = 52; frame[5] = 0;
        memcpy(frame + 6, sol, 52);
        ck_a = ck_b = 0;
        for (i = 2; i < 58; ++i) { ck_a = (ck_a + frame[i]) & 0xff; ck_b = (ck_b + ck_a) & 0xff; }
        frame[58] = (unsigned char)ck_a; frame[59] = (unsigned char)ck_b;
        for (i = 0; i < 60; ++i) loc_ubx_feed(&ubx, frame[i], &us);

        /* First test high hAcc=80000mm (80m multipath spike) -> rejected! */
        pos[20] = 0x80; pos[21] = 0x38; pos[22] = 0x01; pos[23] = 0x00;
        frame[0] = 0xb5; frame[1] = 0x62; frame[2] = 0x01; frame[3] = 0x02;
        frame[4] = 28; frame[5] = 0;
        memcpy(frame + 6, pos, 28);
        ck_a = ck_b = 0;
        for (i = 2; i < 34; ++i) { ck_a = (ck_a + frame[i]) & 0xff; ck_b = (ck_b + ck_a) & 0xff; }
        frame[34] = (unsigned char)ck_a; frame[35] = (unsigned char)ck_b;
        for (i = 0; i < 36; ++i) loc_ubx_feed(&ubx, frame[i], &us);
        check_u("ubx multipath hAcc>45m rejected", (unsigned)(us.fix_quality == 0 && !(us.flags & CP_LOC_F_GPS)), 1);

        /* Now hAcc=4000mm (4m clean fix) -> accepted! */
        pos[20] = 0xa0; pos[21] = 0x0f; pos[22] = 0x00; pos[23] = 0x00;
        frame[0] = 0xb5; frame[1] = 0x62; frame[2] = 0x01; frame[3] = 0x02;
        frame[4] = 28; frame[5] = 0;
        memcpy(frame + 6, pos, 28);
        ck_a = ck_b = 0;
        for (i = 2; i < 34; ++i) { ck_a = (ck_a + frame[i]) & 0xff; ck_b = (ck_b + ck_a) & 0xff; }
        frame[34] = (unsigned char)ck_a; frame[35] = (unsigned char)ck_b;
        for (i = 0; i < 36; ++i) loc_ubx_feed(&ubx, frame[i], &us);
        check_u("ubx clean 3D fix accepted", (unsigned)(us.fix_quality == 1 && (us.flags & CP_LOC_F_GPS)), 1);
    }

    /* 6. 0xFFFA StartLocationInformation parsing: standard presence params 0, 1, 3 */
    {
        const unsigned char p1[] = {
            0x00, 0x04, 0x00, 0x00, /* GPGGA */
            0x00, 0x04, 0x00, 0x01, /* GPRMC */
            0x00, 0x04, 0x00, 0x03  /* PASCD */
        };
        check_u("fffa standard", loc_parse_start(p1, sizeof(p1)),
                CP_LOC_REQ_GPGGA | CP_LOC_REQ_GPRMC | CP_LOC_REQ_PASCD);

        /* Variant with u16 ComponentIdentifier at param 0, sentence IDs at 1..7 */
        const unsigned char p2[] = {
            0x00, 0x06, 0x00, 0x00, 0x00, 0x01, /* ComponentIdentifier = 1 */
            0x00, 0x04, 0x00, 0x01,             /* GPGGA */
            0x00, 0x04, 0x00, 0x04              /* PASCD */
        };
        check_u("fffa with comp id", loc_parse_start(p2, sizeof(p2)),
                CP_LOC_REQ_GPGGA | CP_LOC_REQ_PASCD);
    }

    /* 7. BMW CDS GPS parsing + CCW->CW heading + signed altitude + GCJ-02->WGS-84 verified against real car capture */
    {
        struct cp_loc_sample cs;
        const char* cds_real =
            "navigation.GPSPosition {\"GPSPosition\":{\"latitude\":22.884563,\"longitude\":114.080467}}\n"
            "navigation.GPSExtendedInfo {\"GPSExtendedInfo\":{\"altitude\":28,\"heading\":129,\"quality\":399,\"speed\":32768}}\n";
        const char* cds_neg_alt =
            "navigation.GPSPosition {\"GPSPosition\":{\"latitude\":22.884563,\"longitude\":114.080467}}\n"
            "navigation.GPSExtendedInfo {\"GPSExtendedInfo\":{\"altitude\":65530,\"heading\":192,\"quality\":399,\"speed\":32768}}\n";
        const char* cds_nofix =
            "navigation.GPSPosition {\"GPSPosition\":{\"latitude\":22.884563,\"longitude\":114.080467}}\n"
            "navigation.GPSExtendedInfo {\"GPSExtendedInfo\":{\"altitude\":28,\"heading\":129,\"quality\":0,\"speed\":32768}}\n";
        memset(&cs, 0, sizeof(cs));
        check_u("cds gps parse ok", (unsigned)loc_parse_cds_gps(cds_real, 1, &cs), 1);
        /* BMW CDS heading 129 (0..255 CCW BAM) -> (256 - 129) * 360/256 = 178.59375 CW compass bearing */
        check_u("cds gps fix=1 alt=28 hdg=178.6(cw) hdop=2.0",
                (unsigned)(cs.fix_quality == 1 && (cs.flags & CP_LOC_F_GPS) &&
                           cs.alt_m == 28.0 && fabs(cs.heading_deg - 178.59375) < 0.01 && cs.hdop == 2.0f), 1);
        /* Converted WGS-84 must match car's simultaneous raw u-blox WGS-84 (22.887135, 114.075262) within ~10 m */
        check_u("cds gcj02->wgs84 matches car u-blox",
                (unsigned)(fabs(cs.lat_deg - 22.887135) < 0.0001 && fabs(cs.lon_deg - 114.075262) < 0.0001), 1);

        /* BMW CDS negative altitude (65530 -> -6 m) and 192 BAM CCW (= East) -> 90.0 CW */
        memset(&cs, 0, sizeof(cs));
        check_u("cds gps neg alt + 192bam->90cw",
                (unsigned)(loc_parse_cds_gps(cds_neg_alt, 1, &cs) == 1 &&
                           cs.alt_m == -6.0 && fabs(cs.heading_deg - 90.0) < 0.01), 1);

        /* Wrapping across North: raw 254 -> 2.8125 deg CW, raw 3 -> 355.78125 deg CW */
        memset(&cs, 0, sizeof(cs));
        check_u("cds gps north wrap raw=254->2.8cw",
                (unsigned)(loc_parse_cds_gps(
                    "navigation.GPSPosition {\"GPSPosition\":{\"latitude\":22.810796,\"longitude\":114.082657}}\n"
                    "navigation.GPSExtendedInfo {\"GPSExtendedInfo\":{\"altitude\":0,\"heading\":254,\"quality\":399,\"speed\":32768}}\n",
                    1, &cs) == 1 && fabs(cs.heading_deg - 2.8125) < 0.01), 1);

        memset(&cs, 0, sizeof(cs));
        check_u("cds gps indoor quality=35 hdop=4.5",
                (unsigned)(loc_parse_cds_gps(
                    "navigation.GPSPosition {\"GPSPosition\":{\"latitude\":22.810796,\"longitude\":114.082657}}\n"
                    "navigation.GPSExtendedInfo {\"GPSExtendedInfo\":{\"altitude\":0,\"heading\":16,\"quality\":35,\"speed\":32768}}\n",
                    1, &cs) == 1 && cs.sats == 4 && cs.hdop == 4.5f), 1);

        memset(&cs, 0, sizeof(cs));
        check_u("cds gps quality=0 no-fix",
                (unsigned)(loc_parse_cds_gps(cds_nofix, 1, &cs) == 1 && cs.fix_quality == 0 && !(cs.flags & CP_LOC_F_GPS)), 1);
    }

    printf("%d of %d checks passed\n", g_n - g_fail, g_n);
    return g_fail ? 1 : 0;
}
