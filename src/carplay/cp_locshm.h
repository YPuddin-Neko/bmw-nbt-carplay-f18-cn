/* Shared telemetry structure for CarPlay external GNSS + vehicle wheel speed (iAP2 LocationInformation).
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Producer (either HMI CDS hook for Route A, or a QNX DSI/sensor reader for Route B) writes samples into
 * /dev/shmem/nbt-car-loc using a seqlock (increment seq to odd before write, even after write).
 * For quick bench/parked testing, cp_loc.c also accepts a plain-text fallback file /fs/ram3/nbt-car-loc.
 */
#ifndef NBT_CARPLAY_CP_LOCSHM_H
#define NBT_CARPLAY_CP_LOCSHM_H

#include <stdint.h>

#define CP_LOC_SHM_PATH  "/dev/shmem/nbt-car-loc"
#define CP_LOC_TEXT_PATH "/fs/ram3/nbt-car-loc"
#define CP_LOC_MAGIC     0x4E424C43u /* "NBLC" */
#define CP_LOC_VERSION   1u

enum {
    CP_LOC_F_GPS    = 1u << 0, /* lat/lon/alt/heading valid */
    CP_LOC_F_SPEED  = 1u << 1, /* vehicle speed (from wheel speed / DSC) valid */
    CP_LOC_F_WHEELS = 1u << 2, /* 4 individual wheel speeds valid */
    CP_LOC_F_GYRO   = 1u << 3  /* yaw/pitch/roll rate valid */
};

struct cp_loc_sample {
    uint32_t magic;
    uint32_t version;
    volatile uint32_t seq;      /* seqlock: odd while updating, even when consistent */
    uint32_t flags;             /* CP_LOC_F_* bitmask */

    /* GNSS position (WGS-84) */
    double lat_deg;             /* +N / -S */
    double lon_deg;             /* +E / -W */
    double alt_m;               /* altitude above mean sea level, metres */
    double heading_deg;         /* true course over ground, 0..360 deg */
    double gps_speed_mps;       /* GNSS ground speed, m/s */
    float hdop;                 /* horizontal dilution of precision (e.g. 1.0) */
    uint8_t fix_quality;        /* 0 = invalid, 1 = GPS fix, 2 = DGPS */
    uint8_t sats;               /* satellites in use */
    uint8_t reserved0[2];
    int64_t gps_mono_ms;        /* CLOCK_MONOTONIC timestamp of last GNSS fix */
    int64_t gps_utc_ms;         /* UTC epoch milliseconds (0 = use wall clock) */

    /* Vehicle wheel speed & gear (for Apple $PASCD dead reckoning) */
    double speed_mps;           /* combined vehicle speed, m/s (>= 0) */
    double wheel_mps[4];        /* optional FL, FR, RL, RR wheel speeds, m/s */
    char gear;                  /* 'P', 'R', 'N', 'D', or 'U' (unknown) */
    uint8_t reserved1[7];
    int64_t speed_mono_ms;      /* CLOCK_MONOTONIC timestamp of last speed sample */

    /* Optional gyroscope (for future $PAGCD) */
    double gyro_dps[3];         /* x, y, z angular rate, deg/s */
    int64_t gyro_mono_ms;
};

#endif
