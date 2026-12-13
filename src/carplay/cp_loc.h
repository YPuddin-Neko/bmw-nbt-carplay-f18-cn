/* nbt_carplay: iAP2 LocationInformation (0xFFFA / 0xFFFB / 0xFFFC) encoder and telemetry reader.
 * SPDX-License-Identifier: GPL-3.0-only
 */
#ifndef NBT_CARPLAY_CP_LOC_H
#define NBT_CARPLAY_CP_LOC_H

#include <stddef.h>
#include "cp_locshm.h"

/* Bitmask of iAP2 LocationInformation NMEA/sensor types requested by the iPhone in 0xFFFA */
enum {
    CP_LOC_REQ_GPGGA = 1u << 0, /* param 0: GlobalPositioningSystemFixData */
    CP_LOC_REQ_GPRMC = 1u << 1, /* param 1: RecommendedMinimumSpecificGPSTransitData */
    CP_LOC_REQ_GPGSV = 1u << 2, /* param 2: GPSSatellitesInView */
    CP_LOC_REQ_PASCD = 1u << 3, /* param 3: VehicleSpeedData ($PASCD) */
    CP_LOC_REQ_PAGCD = 1u << 4, /* param 4: VehicleGyroData ($PAGCD) */
    CP_LOC_REQ_PAACD = 1u << 5, /* param 5: VehicleAccelerometerData ($PAACD) */
    CP_LOC_REQ_GPHDT = 1u << 6  /* param 6: VehicleHeadingData ($GPHDT) */
};

/* Runtime enable checks: independent carplay.spd ($PASCD) and carplay.gps ($GPGGA/$GPRMC) flags,
 * with backward compatibility for legacy carplay.loc and NBT_CP_LOC / NBT_CP_LOC_SPD / NBT_CP_LOC_GPS. */
int loc_spd_enabled(void);
int loc_gps_enabled(void);
int loc_enabled(void);

/* Pure helpers (also exercised by test_loc_host.c) */
unsigned char loc_nmea_checksum(const char* body);
int loc_format_gpgga(const struct cp_loc_sample* s, char* out, size_t size);
int loc_format_gprmc(const struct cp_loc_sample* s, char* out, size_t size);
int loc_format_pascd(const struct cp_loc_sample* s, double mono_sec, const double* dt_offsets,
                     const double* speeds_mps, unsigned count, char* out, size_t size);

/* Parse 0xFFFA StartLocationInformation parameters -> CP_LOC_REQ_* mask. */
unsigned loc_parse_start(const unsigned char* params, unsigned n);

/* Pure u-blox UBX parser (feeds raw bytes from /dev/nav/gps into a cp_loc_sample). */
struct loc_ubx_parser {
    unsigned state;
    unsigned char cls, id, ck_a, ck_b, rx_a;
    unsigned len, pos;
    unsigned char buf[128];
    unsigned sol_seen;
    unsigned sol_ok;
    unsigned hacc_mm;
    int have_utc_offset;
    int64_t utc_offset_ms;
    int64_t last_fix_mono_ms;
};
void loc_ubx_init(struct loc_ubx_parser* p);
/* Feed one byte; returns 1 when a valid checksummed NAV frame updated *out. */
int loc_ubx_feed(struct loc_ubx_parser* p, unsigned char b, struct cp_loc_sample* out);

/* Exact iterative GCJ-02 -> WGS-84 conversion (China NBT chineseGPS_Encoding output -> raw WGS-84 for iAP2). */
void loc_gcj02_to_wgs84(double gcj_lat, double gcj_lon, double* wgs_lat, double* wgs_lon);

/* Parse BMW HmiMain3D CDS /fs/ram3/nbt-car-gps text into sample. Returns 1 if valid coordinates parsed. */
int loc_parse_cds_gps(const char* text, int is_gcj02, struct cp_loc_sample* out);

/* Read latest telemetry (priority: /fs/ram3/nbt-car-loc override -> /dev/shmem/nbt-car-loc ->
 * BMW CDS /fs/ram3/nbt-car-gps + /fs/ram3/nbt-aa-trip + /fs/ram3/nbt-aa-gear). Returns 1 if valid. */
int loc_read_sample(struct cp_loc_sample* out);

#endif
