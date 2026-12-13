// SPDX-License-Identifier: GPL-3.0-only
//
// Host unit test for cluster_text.hpp (HUDTerminal 0x210 encoding and UTF-8 street fitting).
//   g++ -std=c++11 -Wall -Wextra -I. test_cluster_text_host.cpp -o /tmp/tct && /tmp/tct
#include "cluster_text.hpp"
#include <stdio.h>
#include <string.h>

static int g_fail = 0, g_n = 0;

static std::string hex(const std::vector<uint8_t>& v) {
    std::string s;
    char b[3];
    for (size_t i = 0; i < v.size(); ++i) { snprintf(b, sizeof(b), "%02x", v[i]); s += b; }
    return s;
}

static void checkHex(const char* what, const std::vector<uint8_t>& got, const char* want) {
    ++g_n;
    const std::string h = hex(got);
    if (h == want) return;
    ++g_fail;
    printf("FAIL %s\n  got  %s\n  want %s\n", what, h.c_str(), want);
}

static void checkStr(const char* what, const std::string& got, const char* want) {
    ++g_n;
    if (got == want) return;
    ++g_fail;
    printf("FAIL %s\n  got  '%s'\n  want '%s'\n", what, got.c_str(), want);
}

int main() {
    using namespace cluster_text;

    // 1. Pure Latin/German keeps byte-identical ISO-8859-15 (encoding 0x01)
    checkHex("latin iso", encodeHudText(0x001A, "Rh\xc3\xb6nstr.", kUtf16Zero),
             "001a015268f66e7374722e00");
    checkStr("german fit", fitStreet("Richtung Hauptstra\xc3\x9f" "e"), "Hauptstr.");

    // 2. Chinese road name: "中环路" = U+4E2D U+73AF U+8DEF
    const std::string cn = "\xe4\xb8\xad\xe7\x8e\xaf\xe8\xb7\xaf";
    checkHex("cn utf16-0", encodeHudText(0x001A, cn, kUtf16Zero),
             "001a004e2d73af8def0000");
    checkHex("cn utf16-2", encodeHudText(0x001A, cn, kUtf16Two),
             "001a024e2d73af8def0000");
    checkHex("cn utf8-2", encodeHudText(0x001A, cn, kUtf8Two),
             "001a02e4b8ade78eafe8b7af00");
    checkHex("cn utf16le-0", encodeHudText(0x001A, cn, kUtf16LeZero),
             "001a002d4eaf73ef8d0000");
    checkHex("cn iso fallback", encodeHudText(0x001A, cn, kIsoOnly),
             "001a013f3f3f00");

    // 3. Mixed ASCII + Chinese road name: "G2 京沪高速" (G=1, 2=1, sp=1, 4xCJK=8 -> 11 cols, fits in 16)
    const std::string mixed = "G2 \xe4\xba\xac\xe6\xb2\xaa\xe9\xab\x98\xe9\x80\x9f";
    checkStr("mixed fits", fitStreet(mixed, 16), mixed.c_str());

    // 4. Long Chinese road name truncation respects UTF-8 boundaries and column width (16 cols = 8 CJK chars)
    // "上海市浦东新区世纪大道东段" (13 chars -> 8 chars "上海市浦东新区世")
    const std::string longCn =
        "\xe4\xb8\x8a\xe6\xb5\xb7\xe5\xb8\x82\xe6\xb5\xa6\xe4\xb8\x9c\xe6\x96\xb0\xe5\x8c\xba"
        "\xe4\xb8\x96\xe7\xba\xaa\xe5\xa4\xa7\xe9\x81\x93\xe4\xb8\x9c\xe6\xae\xb5";
    const std::string wantCn =
        "\xe4\xb8\x8a\xe6\xb5\xb7\xe5\xb8\x82\xe6\xb5\xa6\xe4\xb8\x9c\xe6\x96\xb0\xe5\x8c\xba\xe4\xb8\x96";
    checkStr("long cn cut", fitStreet(longCn, 16), wantCn.c_str());

    // 5. Mode parser
    ++g_n;
    if (parseCjkMode("utf16-0") != kUtf16Zero || parseCjkMode("utf16-2") != kUtf16Two ||
        parseCjkMode("utf8-2") != kUtf8Two || parseCjkMode("utf16le-0") != kUtf16LeZero ||
        parseCjkMode("iso") != kIsoOnly) {
        ++g_fail;
        printf("FAIL parseCjkMode\n");
    }

    printf("%d of %d checks passed\n", g_n - g_fail, g_n);
    return g_fail ? 1 : 0;
}
