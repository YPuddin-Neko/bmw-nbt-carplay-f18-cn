// Host test of dr_page.hpp, the lines of iDrive's page Advanced > Dead reckoning.
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//   g++ -Wall -Wextra -Isrc/idrive src/idrive/test_dr_page_host.cpp -o /tmp/tdp && /tmp/tdp
#include "dr_page.hpp"

static int g_fail = 0, g_n = 0;
static char L[drpage::kLines][drpage::kWidth];
static void line(const char* what, int i, const char* want) {
    ++g_n;
    if (strcmp(L[i], want)) { ++g_fail; printf("FAIL %s, line %d:\n  got      \"%s\"\n  expected \"%s\"\n", what, i, L[i], want); }
}
static void check(const char* what, bool ok) { ++g_n; if (!ok) { ++g_fail; printf("FAIL %s\n", what); } }

int main() {
    setenv("TZ", "EET-2", 1);
    tzset();
    check("nothing: no reset", !drpage::lines("", "", 0, false, L));
    line("nothing", 0, "状态：尚未学习");
    line("nothing", 1, "连接 CarPlay 并行驶即可开始学习");
    line("nothing", 2, "");
    const char* step = "state=learning\nwhy=\npaths=2\npaths_need=10\nturns=3\nturns_need=3\nscale=0.0000000\nlearned=0\n";
    check("learning: there is something to reset", drpage::lines(step, "", 0, true, L));
    line("learning", 0, "状态：学习中，60%");
    line("learning", 1, "步骤 1：匀速直线 100 米：2 / 10");
    line("learning", 2, "步骤 2：弯道样本：3 / 3（已完成）");
    line("learning", 3, "请以 18 km/h 以上速度匀速直行");
    line("learning", 4, "学习完成前请保持 CarPlay 连接");
    drpage::lines(step, "", 0, false, L);
    line("the session over before it was ready: lost", 0, "状态：尚未学习");
    drpage::lines("state=learning\npaths=0\npaths_need=10\nturns=0\nturns_need=3\n", "", 0, true, L);
    line("the start", 0, "状态：学习中，0%");
    line("the start", 3, "请以 18 km/h 以上速度匀速直行并过弯");
    drpage::lines("state=learning\npaths=10\npaths_need=10\nturns=1\nturns_need=3\n", "", 0, true, L);
    line("bends left", 0, "状态：学习中，66%");
    line("bends left", 3, "请以 18 km/h 以上速度完成几次转弯");
    const char* kept = "0.0101283 1\nlearned=1797346320\nchanged=0\nupdates=0\n";   // 2026-12-15 14:52 UTC
    check("learned: reset", drpage::lines("", kept, 5, false, L));
    line("after a restart, no phone", 0, "状态：已就绪");
    line("after a restart, no phone", 1, "首次学习：2026-12-15 16:52");
    line("after a restart, no phone", 2, "上次校准：从未更新");
    line("after a restart, no phone", 3, "上次验证：本次开机后尚未验证");
    line("after a restart, no phone", 4, "推算精度：本次开机后尚未测量");
    line("after a restart, no phone", 5, "");
    const char* run = "state=active\nwhy=\npaths=10\npaths_need=10\nturns=3\nturns_need=3\nscale=0.0101283\nlearned=1\nchanged=0\n"
                      "updates=0\nconfirmed=1797350000\noff=4.4\noff_after=500\nchecks=12\noffs=3.9,4.4\ngone_off=12\ngone_m=800\n";
    drpage::lines(run, "0.0101283 1\nlearned=1797346320\nchanged=1797346380\nupdates=2\n", 0, true, L);
    line("in a tunnel", 0, "状态：推算中（当前无 GPS 信号）");
    line("in a tunnel", 2, "上次校准：2026-12-15 16:53（第 2 次）");
    line("in a tunnel", 3, "上次验证：2026-12-15 17:53");
    line("in a tunnel", 4, "推算精度：行驶 500 米偏差 4 米（12 次）");
    line("in a tunnel", 5, "上次无 GPS 推算：行驶 800 米偏差 12 米");
    drpage::lines(run, kept, 0, false, L);
    line("the session over: not in use", 0, "状态：已就绪");
    line("the session over: its numbers stay", 4, "推算精度：行驶 500 米偏差 4 米（12 次）");
    drpage::lines("", "0.0101283 1\n", 1797346320, false, L);
    line("the first version's file: its own date", 1, "首次学习：2026-12-15 16:52");
    drpage::lines("state=waiting\nwhy=no wheel ticks\n", kept, 0, true, L);
    line("no wheels", 0, "状态：已学习，但未收到原车轮速数据");
    drpage::lines("state=waiting\nwhy=no yaw rate\n", kept, 0, true, L);
    line("no yaw", 0, "状态：已学习，但未收到原车横摆角速度");
    check("a damaged file: as none", !drpage::lines("", "99 7\n", 5, false, L));
    line("a damaged file", 0, "状态：尚未学习");
    setenv("TZ", "UTC0", 1);
    tzset();
    drpage::lines("", kept, 0, false, L);
    line("no time zone: said so", 1, "首次学习：2026-12-15 14:52 UTC");
    for (int i = 0; i < drpage::kLines; ++i) check("not too long for a line", strlen(L[i]) < 90);
    printf("%d checks, %d failed\n", g_n, g_fail);
    return g_fail != 0;
}
