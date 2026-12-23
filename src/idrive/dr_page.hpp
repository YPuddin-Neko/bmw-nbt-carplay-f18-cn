// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//
// dr_page.hpp - the grey lines of iDrive's page Advanced > Dead reckoning (page 61, user 2026-12-15): what nbt_carplay
// learned of the wheels and the yaw rate (cp_dr.c), or how far the learning is. Free text, English only, as Logging's.
//   ram    /fs/ram3/nbt-aa-dr (key=value, cp_loc_feed.c), "" = none: the current session's (live), or the last one's
//          since the head unit's start
//   kept   carplay/wheel-scale in the package: "<m per tick> <sign>", learned=, changed=, updates= ("" = none)
//   keptAt that file's time, for the first version's file, which has no dates
// Pure, host-tested (test_dr_page_host.cpp).
#ifndef NBT_DR_PAGE_HPP
#define NBT_DR_PAGE_HPP

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

namespace drpage {

enum { kLines = 6, kWidth = 96 };

// the text after "key=" at a line's start, 0 = none
inline const char* find(const char* text, const char* key) {
    const size_t n = strlen(key);
    for (const char* p = text; p; p = strchr(p, '\n'), p = p ? p + 1 : 0)
        if (!strncmp(p, key, n) && p[n] == '=') return p + n + 1;
    return 0;
}
inline double num(const char* text, const char* key) { const char* p = find(text, key); return p ? atof(p) : 0; }
inline bool is(const char* text, const char* key, const char* v) {
    const char* p = find(text, key);
    return p && !strncmp(p, v, strlen(v)) && (p[strlen(v)] == '\n' || !p[strlen(v)]);
}

// "2026-12-15 18:52" in iDrive's time zone, with " UTC" where local time matches UTC
inline void date(double utc, char* out, size_t size) {
    const time_t t = (time_t)utc;
    struct tm l, u;
    memset(&l, 0, sizeof(l));
    memset(&u, 0, sizeof(u));
    localtime_r(&t, &l);
    gmtime_r(&t, &u);
    snprintf(out, size, "%04d-%02d-%02d %02d:%02d%s", l.tm_year + 1900, l.tm_mon + 1, l.tm_mday, l.tm_hour,
             l.tm_min, l.tm_hour == u.tm_hour && l.tm_min == u.tm_min ? " UTC" : "");
}

// the lines, an empty one is hidden; true = there is something to reset
inline bool lines(const char* ram, const char* kept, double keptAt, bool live, char out[kLines][kWidth]) {
    char d[48];
    double scale = 0;
    int sign = 0;
    for (int i = 0; i < kLines; ++i) out[i][0] = 0;
    const bool have = sscanf(kept, "%lf %d", &scale, &sign) == 2 && scale > 0.0001 && scale < 1 && (sign == 1 || sign == -1);
    if (live && is(ram, "state", "learning")) {
        const int p = (int)num(ram, "paths"), pn = (int)num(ram, "paths_need"), t = (int)num(ram, "turns"),
                  tn = (int)num(ram, "turns_need");
        snprintf(out[0], kWidth, "状态：学习中，%d%%", (pn > 0 ? 50 * p / pn : 0) + (tn > 0 ? 50 * t / tn : 0));
        snprintf(out[1], kWidth, "步骤 1：匀速直线 100 米：%d / %d%s", p, pn, p >= pn ? "（已完成）" : "");
        snprintf(out[2], kWidth, "步骤 2：弯道样本：%d / %d%s", t, tn, t >= tn ? "（已完成）" : "");
        snprintf(out[3], kWidth, "%s", p >= pn && t >= tn ? "直线样本偏差偏大，请继续匀速行驶" :
                 p < pn && t < tn ? "请以 18 km/h 以上速度匀速直行并过弯" :
                 p < pn ? "请以 18 km/h 以上速度匀速直行" : "请以 18 km/h 以上速度完成几次转弯");
        snprintf(out[4], kWidth, "%s", "学习完成前请保持 CarPlay 连接");
        return p > 0 || t > 0;
    }
    if (!have) {
        snprintf(out[0], kWidth, "%s", "状态：尚未学习");
        snprintf(out[1], kWidth, "%s", "连接 CarPlay 并行驶即可开始学习");
        return false;
    }
    if (live && is(ram, "state", "active")) snprintf(out[0], kWidth, "%s", "状态：推算中（当前无 GPS 信号）");
    else if (live && is(ram, "state", "waiting"))
        snprintf(out[0], kWidth, "状态：已学习，但%s", is(ram, "why", "no yaw rate") ? "未收到原车横摆角速度" :
                                                                                     "未收到原车轮速数据");
    else snprintf(out[0], kWidth, "%s", "状态：已就绪");
    const double learned = num(kept, "learned") > 0 ? num(kept, "learned") : keptAt, changed = num(kept, "changed");
    const int updates = (int)num(kept, "updates");
    if (learned > 0) date(learned, d, sizeof(d));
    snprintf(out[1], kWidth, "首次学习：%s", learned > 0 ? d : "日期未知");
    if (updates <= 0) snprintf(out[2], kWidth, "%s", "上次校准：从未更新");
    else {
        if (changed > 0) date(changed, d, sizeof(d));
        snprintf(out[2], kWidth, "上次校准：%s（第 %d 次）", changed > 0 ? d : "日期未知", updates);
    }
    const double confirmed = num(ram, "confirmed");
    if (confirmed > 0) date(confirmed, d, sizeof(d));
    snprintf(out[3], kWidth, "上次验证：%s", confirmed > 0 ? d : "本次开机后尚未验证");
    const int checks = (int)num(ram, "checks");
    if (checks > 0)
        snprintf(out[4], kWidth, "推算精度：行驶 %.0f 米偏差 %.0f 米（%d 次）", num(ram, "off_after"), num(ram, "off"), checks);
    else snprintf(out[4], kWidth, "%s", "推算精度：本次开机后尚未测量");
    if (num(ram, "gone_m") > 0)
        snprintf(out[5], kWidth, "上次无 GPS 推算：行驶 %.0f 米偏差 %.0f 米", num(ram, "gone_m"), num(ram, "gone_off"));
    return true;
}

}   // namespace drpage

#endif
