// SPDX-License-Identifier: GPL-3.0-only
//
// cluster_text.hpp - UTF-8 text fitting and MOST HUDTerminal (FBlock 0x82, fkt 0x210)
// string encoding with CJK / Chinese support for BMW NBT instrument clusters (6WB).
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

namespace cluster_text {

// MOST string encoding variants for HUDTerminal fkt 0x210:
//   [inst u16][encoding u8][encoded text][NUL (1 byte for 8-bit, 2 bytes for UTF-16)]
// On European 6WB clusters, 0x01 = ISO-8859-15 is car-verified.
// For CJK strings (codepoints > 0xFF, excluding Euro U+20AC), the cluster expects Unicode;
// standard MOST uses 0x00 = UTF-16BE (matching kombi_list.hpp FBlock CA), 0x02 = UTF-8.
// All variants are selectable at runtime via NBT_CLUSTER_CJK or cluster.cjk so a single
// --text-test run on the target cluster confirms the exact wire format.
enum CjkMode {
    kUtf16Zero = 0,   // encoding 0x00 + UTF-16BE + 00 00 (default, MOST spec / FBlock CA)
    kUtf16Two  = 1,   // encoding 0x02 + UTF-16BE + 00 00
    kUtf8Two   = 2,   // encoding 0x02 + UTF-8    + 00
    kUtf16LeZero = 3, // encoding 0x00 + UTF-16LE + 00 00
    kIsoOnly   = 4    // encoding 0x01 + ISO-8859-15 + 00 (legacy fallback)
};

inline CjkMode parseCjkMode(const char* s) {
    if (!s || !s[0]) return kUtf16Zero;
    if (!strcmp(s, "utf16-0") || !strcmp(s, "utf16be-0") || !strcmp(s, "utf16")) return kUtf16Zero;
    if (!strcmp(s, "utf16-2") || !strcmp(s, "utf16be-2")) return kUtf16Two;
    if (!strcmp(s, "utf8-2") || !strcmp(s, "utf8")) return kUtf8Two;
    if (!strcmp(s, "utf16le-0") || !strcmp(s, "utf16le")) return kUtf16LeZero;
    if (!strcmp(s, "iso")) return kIsoOnly;
    return kUtf16Zero;
}

inline const char* cjkModeName(CjkMode m) {
    switch (m) {
        case kUtf16Zero:   return "utf16-0";
        case kUtf16Two:    return "utf16-2";
        case kUtf8Two:     return "utf8-2";
        case kUtf16LeZero: return "utf16le-0";
        case kIsoOnly:     return "iso";
        default:           return "utf16-0";
    }
}

// Decode one UTF-8 codepoint starting at s[i], advancing i. Invalid bytes yield '?'.
inline unsigned nextCodepoint(const std::string& s, size_t& i) {
    const unsigned char c = (unsigned char)s[i];
    if (c < 0x80) { ++i; return c; }
    unsigned cp = 0;
    size_t n = 0;
    if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; n = 2; }
    else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; n = 3; }
    else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; n = 4; }
    else { ++i; return '?'; }
    if (i + n > s.size()) { i = s.size(); return '?'; }
    for (size_t k = 1; k < n; ++k) {
        const unsigned char d = (unsigned char)s[i + k];
        if ((d & 0xC0) != 0x80) { i += k; return '?'; }
        cp = (cp << 6) | (d & 0x3F);
    }
    i += n;
    return cp;
}

// True if the UTF-8 string contains any character outside ISO-8859-15 (e.g. CJK).
inline bool needsUnicode(const std::string& utf8) {
    for (size_t i = 0; i < utf8.size();) {
        const unsigned cp = nextCodepoint(utf8, i);
        if (cp > 0xFF && cp != 0x20AC) return true;
    }
    return false;
}

// UTF-8 -> ISO-8859-15 (Latin-1 range directly, Euro sign -> 0xA4, everything else '?').
inline std::string toIso(const std::string& utf8) {
    std::string o;
    for (size_t i = 0; i < utf8.size();) {
        const unsigned cp = nextCodepoint(utf8, i);
        if (cp < 0x80 || (cp >= 0xA0 && cp <= 0xFF)) o += (char)cp;
        else if (cp == 0x20AC) o += (char)0xA4;
        else o += '?';
    }
    return o;
}

// Approximate display columns on the cluster font (CJK / fullwidth = 2, Latin = 1).
inline int charCols(unsigned cp) {
    if (cp >= 0x1100 && (
            (cp <= 0x115F) || cp == 0x2329 || cp == 0x232A ||
            (cp >= 0x2E80 && cp <= 0xA4CF && cp != 0x303F) ||
            (cp >= 0xAC00 && cp <= 0xD7A3) ||
            (cp >= 0xF900 && cp <= 0xFAFF) ||
            (cp >= 0xFE10 && cp <= 0xFE19) ||
            (cp >= 0xFE30 && cp <= 0xFE6F) ||
            (cp >= 0xFF00 && cp <= 0xFF60) ||
            (cp >= 0xFFE0 && cp <= 0xFFE6)))
        return 2;
    return 1;
}

// Fit a street name into the cluster top-line field (~15 Latin columns, ~8 CJK characters).
// Keeps UTF-8 intact (never splits multi-byte characters).
inline std::string fitStreet(const std::string& utf8In, int maxCols = 16) {
    if (!needsUnicode(utf8In)) {
        std::string s = utf8In;
        static const char* const kLong[] = { "stra\xc3\x9f" "e", "Stra\xc3\x9f" "e", "strasse", "Strasse" };
        for (int i = 0; i < 4; ++i) {
            size_t p = s.find(kLong[i]);
            if (p != std::string::npos) s.replace(p, strlen(kLong[i]), i % 2 ? "Str." : "str.");
        }
        if ((int)s.size() <= 15) return s;
        if (s.compare(0, 9, "Richtung ") == 0) s.erase(0, 9);
        if ((int)s.size() <= 15) return s;
        size_t cut = s.rfind(' ', 15);
        if (cut == std::string::npos || cut < 6) cut = 14;
        std::string r = s.substr(0, cut);
        while (!r.empty() && (r[r.size() - 1] == ' ' || r[r.size() - 1] == '-')) r.erase(r.size() - 1);
        return r;
    }
    std::string out;
    int cols = 0;
    for (size_t i = 0; i < utf8In.size();) {
        const size_t start = i;
        const unsigned cp = nextCodepoint(utf8In, i);
        const int w = charCols(cp);
        if (cols + w > maxCols) break;
        out.append(utf8In, start, i - start);
        cols += w;
    }
    while (!out.empty() && (out[out.size() - 1] == ' ' || out[out.size() - 1] == '-'))
        out.erase(out.size() - 1);
    return out;
}

// Encode a HUDTerminal TextareaSetText (fkt 0x210) payload.
// When forceUtf16 is true (e.g. Chinese 6WA clusters that decode ALL fkt 0x210 strings as UTF-16BE
// even for ASCII like "30" / "m", turning 'm'+'\0' into U+6D00 '洀'), every non-empty string uses UTF-16.
inline std::vector<uint8_t> encodeHudText(unsigned inst, const std::string& utf8, CjkMode mode, bool forceUtf16 = false) {
    std::vector<uint8_t> b;
    b.push_back((uint8_t)((inst >> 8) & 0xFF));
    b.push_back((uint8_t)(inst & 0xFF));
    const bool useUnicode = (mode != kIsoOnly) && (forceUtf16 || needsUnicode(utf8));
    if (!useUnicode) {
        const std::string iso = toIso(utf8);
        b.push_back(0x01);
        for (size_t i = 0; i < iso.size(); ++i) b.push_back((uint8_t)iso[i]);
        b.push_back(0x00);
        return b;
    }
    if (mode == kUtf8Two && !forceUtf16) {
        b.push_back(0x02);
        for (size_t i = 0; i < utf8.size(); ++i) b.push_back((uint8_t)utf8[i]);
        b.push_back(0x00);
        return b;
    }
    const bool littleEndian = (mode == kUtf16LeZero);
    b.push_back(forceUtf16 ? 0x00 : (mode == kUtf16Two ? 0x02 : 0x00));
    for (size_t i = 0; i < utf8.size();) {
        unsigned cp = nextCodepoint(utf8, i);
        if (cp == 0 || cp > 0xFFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = '?';
        if (littleEndian) {
            b.push_back((uint8_t)(cp & 0xFF));
            b.push_back((uint8_t)((cp >> 8) & 0xFF));
        } else {
            b.push_back((uint8_t)((cp >> 8) & 0xFF));
            b.push_back((uint8_t)(cp & 0xFF));
        }
    }
    b.push_back(0x00);
    b.push_back(0x00);
    return b;
}

}  // namespace cluster_text
