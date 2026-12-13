/* OEM BMW NBT volume popup renderer for libnmsdk AI44 subpictures (608 x 91).
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Geometry matches BMW NBT hmivolumeindicatorpopup.pba / views.pbvs (608x91 panel at y=280 on 1280x480,
 * 446x20 recessed track at x=108 y=14, speaker icon at x=55 y=14, channel label at x=108 y=46).
 * Renders purely into the 6 dedicated volume palette indices (VOL_DARK..VOL_PALE) with 4-bit alpha.
 */
#ifndef NBT_VOL_OEM_H
#define NBT_VOL_OEM_H

#include <stdint.h>
#include <string.h>

enum {
    VOL_W = 608,
    VOL_H = 91,
    VOL_SHOW_MS = 3000,
    VOL_POLL_MS = 50,
    VOL_FADE_MS = 300,
    VOL_FADE_STEPS = 6,
    VOL_BAR_X = 108,
    VOL_BAR_Y = 14,
    VOL_BAR_W = 446,
    VOL_BAR_H = 20,
    VOL_ICON_X = 56,
    VOL_ICON_Y = 13,
    VOL_ICON_W = 26,
    VOL_ICON_H = 28,
    VOL_TEXT_X = 108,
    VOL_TEXT_TOP = 46,
    VOL_GLOW = 26,
    VOL_HALO = 6
};

/* Target display RGB for palette indices VOL_DARK..VOL_PALE (10..15).
 * Pass (b, g, r) into sub_ycrcb() to compensate for OnSubPicturePalette vs PutBitsIndexed byte order. */
static const unsigned char g_vol_rgb[6][3] = {
    {30, 33, 36},     /* VOL_DARK:  metallic charcoal glass panel body */
    {74, 78, 82},     /* VOL_LIGHT: top chrome edge, subtle glass sheen, AA mid-tone */
    {198, 201, 203},  /* VOL_EDGE:  crisp silver slider bezel, top chrome glint, AA highlight */
    {4, 6, 8},        /* VOL_TRACK: recessed black track groove and outer drop shadow */
    {224, 194, 144},  /* VOL_CREAM: OEM BMW warm champagne gold volume fill */
    {254, 250, 238},  /* VOL_PALE:  incandescent glow tip, bottom laser highlight, speaker, text */
};

static const unsigned char g_vol_bayer[4][4] = {
    {0, 8, 2, 10},
    {12, 4, 14, 6},
    {3, 11, 1, 9},
    {15, 7, 13, 5}
};

static double vol_seg_dist2(double px, double py, double ax, double ay, double bx, double by)
{
    const double dx = bx - ax, dy = by - ay, l = dx * dx + dy * dy;
    double t = l > 0.0 ? ((px - ax) * dx + (py - ay) * dy) / l : 0.0;
    if (t < 0.0)
        t = 0.0;
    else if (t > 1.0)
        t = 1.0;
    const double ex = ax + t * dx - px, ey = ay + t * dy - py;
    return ex * ex + ey * ey;
}

/* 4x4 supersampled coverage (0..16) of the OEM BMW speaker icon (26x28 box).
 * When muted, a diagonal slash cuts across with a clean knockout gap around the slash. */
static int vol_oem_speaker_cover(int ix, int iy, int muted)
{
    static const double pts[][2] = {
        {2.5, 9.5}, {9.0, 9.5}, {21.5, 2.5}, {21.5, 25.5}, {9.0, 18.5}, {2.5, 18.5}
    };
    const int n = (int)(sizeof(pts) / sizeof(pts[0]));
    int hit = 0;
    for (int sy = 0; sy < 4; ++sy) {
        for (int sx = 0; sx < 4; ++sx) {
            const double x = ix + (sx + 0.5) * 0.25;
            const double y = iy + (sy + 0.5) * 0.25;
            int on_slash = 0;
            int in_gap = 0;
            if (muted) {
                const double sd2 = vol_seg_dist2(x, y, 1.5, 26.5, 24.0, 4.0);
                if (sd2 <= 1.25 * 1.25)
                    on_slash = 1;
                else if (sd2 <= 3.0 * 3.0)
                    in_gap = 1;
            }
            if (on_slash) {
                ++hit;
                continue;
            }
            if (in_gap)
                continue;
            int on_body = 0;
            for (int i = 0; i < n; ++i) {
                const double* a = pts[i];
                const double* b = pts[(i + 1) % n];
                if (vol_seg_dist2(x, y, a[0], a[1], b[0], b[1]) <= 1.15 * 1.15) {
                    on_body = 1;
                    break;
                }
            }
            if (!on_body && vol_seg_dist2(x, y, 9.0, 9.5, 9.0, 18.5) <= 1.05 * 1.05)
                on_body = 1;
            if (on_body)
                ++hit;
        }
    }
    return hit;
}

/* 4x4 supersampled coverage (0..16) of the inner metallic card (x=1..606, y=1..86, r=4). */
static int vol_oem_card_cover(int col, int row, double inset)
{
    const double x0 = 1.0 + inset, y0 = 1.0 + inset;
    const double x1 = (double)(VOL_W - 1) - inset, y1 = (double)(VOL_H - 4) - inset;
    const double r = 4.0 - inset;
    const double r2 = r > 0.0 ? r * r : 0.0;
    int in = 0;
    for (int sy = 0; sy < 4; ++sy) {
        const double y = row + (sy + 0.5) * 0.25;
        if (y < y0 || y > y1)
            continue;
        for (int sx = 0; sx < 4; ++sx) {
            const double x = col + (sx + 0.5) * 0.25;
            if (x < x0 || x > x1)
                continue;
            if (r <= 0.0) {
                ++in;
                continue;
            }
            const double cx = x < x0 + r ? x0 + r : x > x1 - r ? x1 - r : x;
            const double cy = y < y0 + r ? y0 + r : y > y1 - r ? y1 - r : y;
            if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= r2)
                ++in;
        }
    }
    return in;
}

/* Build the static OEM volume popup base (panel + glass sheen + recessed track + speaker + text) into dst.
 * text_cov is VOL_W * VOL_H grayscale glyph coverage (0..255). */
static void vol_oem_build_base(uint8_t* dst, const uint8_t* text_cov, int muted,
                               int idx_dark, int idx_light, int idx_edge, int idx_track, int idx_pale)
{
    for (int row = 0; row < VOL_H; ++row) {
        for (int col = 0; col < VOL_W; ++col) {
            const int bayer = g_vol_bayer[row & 3][col & 3];
            int index = idx_dark;
            int alpha = 0;

            /* Soft outer drop shadow (rows 0, 87..90, and side edges) */
            if (row >= VOL_H - 4) {
                const int d = row - (VOL_H - 4); /* 0..3 -> shadow fades 7 -> 4 -> 2 -> 1 */
                const int sa = d == 0 ? 7 : d == 1 ? 4 : d == 2 ? 2 : 1;
                if (col >= 2 + d && col < VOL_W - 2 - d) {
                    index = idx_track;
                    alpha = sa;
                }
            } else if (row == 0 && col >= 3 && col < VOL_W - 3) {
                index = idx_track;
                alpha = 2;
            }

            const int cover = vol_oem_card_cover(col, row, 0.0);
            if (cover > 0) {
                const int inner1 = vol_oem_card_cover(col, row, 1.0);
                const int inner2 = vol_oem_card_cover(col, row, 2.0);
                const int inner3 = vol_oem_card_cover(col, row, 3.0);
                if (cover > inner1) {
                    /* Crisp 1 px dark outer bevel */
                    index = idx_track;
                    alpha = 14;
                } else if (row == 2 || (row == 3 && col >= 3 && col < VOL_W - 3)) {
                    /* Signature BMW NBT bright metallic chrome top bar (2 px) */
                    const int shine = (row == 2) ? 7 : 3;
                    index = (bayer < shine) ? idx_edge : idx_light;
                    alpha = 15;
                } else if (row == 4 && col >= 4 && col < VOL_W - 4) {
                    /* Subtle dark inner crease under the chrome top edge */
                    index = (bayer < 4) ? idx_track : idx_dark;
                    alpha = 14;
                } else if (row == VOL_H - 6 && col >= 4 && col < VOL_W - 4) {
                    /* Subtle bottom inner bevel */
                    index = (bayer < 6) ? idx_light : idx_dark;
                    alpha = 14;
                } else if (row == VOL_H - 5) {
                    index = idx_track;
                    alpha = 14;
                } else if (inner1 > inner2 && row > 3 && row < VOL_H - 5) {
                    /* Thin left/right metallic side edges */
                    const int side_lit = row < 48 ? 12 : 7;
                    index = (bayer < side_lit) ? idx_light : idx_dark;
                    alpha = 14;
                } else if (inner2 > inner3 && row > 4 && row < 28) {
                    index = (bayer < 4) ? idx_light : idx_dark;
                    alpha = 14;
                } else {
                    /* Brushed metallic slate glass body with subtle OEM diagonal glass reflection */
                    const double u = (double)col / (double)VOL_W;
                    const double v = (double)(row - 5) / (double)(VOL_H - 11);
                    /* Gentle vertical sheen (matches 0x17010368: ~52 at top -> ~30 at bottom) */
                    double sheen = (1.0 - v) * 0.22;
                    /* Diagonal curved glass reflection sweeping from bottom-left toward top-right */
                    const double curve_y = 75.0 - 63.0 * u + 12.0 * u * u;
                    if ((double)row < curve_y) {
                        const double dist = (curve_y - (double)row) / 68.0;
                        sheen += 0.06 + 0.14 * (1.0 - u * 0.55) * (1.0 - dist * 0.35);
                    }
                    /* Subtle top-left corner sheen */
                    if (u < 0.22 && v < 0.45) {
                        const double tl = (1.0 - u / 0.22) * (1.0 - v / 0.45);
                        sheen += 0.14 * tl;
                    }
                    if (sheen > 0.52)
                        sheen = 0.52;
                    const int thr = (int)(sheen * 16.0 + 0.5);
                    index = (bayer < thr) ? idx_light : idx_dark;
                    alpha = 14;
                }
                alpha = (alpha * cover + 8) / 16;
                if (alpha > 15)
                    alpha = 15;
            }

            /* Recessed slider track (446 x 20 at x=108, y=14) */
            const int bx = col - VOL_BAR_X, bry = row - VOL_BAR_Y;
            if (bx >= 0 && bx < VOL_BAR_W && bry >= 0 && bry < VOL_BAR_H) {
                alpha = 15;
                if (bry == 0) {
                    /* Crisp bright silver top bezel */
                    index = (bx == 0 || bx == VOL_BAR_W - 1) ? idx_light : idx_edge;
                } else if (bry == VOL_BAR_H - 1) {
                    /* Silver bottom bezel */
                    index = (bx == 0 || bx == VOL_BAR_W - 1) ? idx_light : idx_edge;
                } else if (bx == 0 || bx == VOL_BAR_W - 1) {
                    index = idx_edge;
                } else if (bry == 1) {
                    /* Top recessed inner shadow bevel */
                    index = (bayer < 8) ? idx_light : idx_dark;
                } else if (bry == VOL_BAR_H - 2) {
                    /* Bottom recessed inner bevel */
                    index = idx_dark;
                } else {
                    /* Pitch-black recessed groove (16 px tall) */
                    index = idx_track;
                }
            }

            /* Anti-aliased speaker icon (26 x 28 at x=56, y=13) */
            const int ix = col - VOL_ICON_X, iy = row - VOL_ICON_Y;
            if (ix >= 0 && ix < VOL_ICON_W && iy >= 0 && iy < VOL_ICON_H) {
                const int sc = vol_oem_speaker_cover(ix, iy, muted);
                if (sc >= 12) {
                    index = idx_pale;
                    alpha = 15;
                } else if (sc >= 7) {
                    index = idx_edge;
                    alpha = 15;
                } else if (sc >= 3) {
                    index = idx_light;
                    alpha = 15;
                }
            }

            /* Label text coverage (left-aligned under track, #FCFCFC) */
            const unsigned tc = text_cov[row * VOL_W + col];
            if (tc >= 36) {
                index = tc < 105 ? idx_light : tc < 185 ? idx_edge : idx_pale;
                alpha = 15;
            }

            dst[row * VOL_W + col] = alpha ? (uint8_t)((alpha << 4) | index) : 0;
        }
    }
}

/* Render OEM champagne-gold 3D fill + bottom laser highlight + incandescent tip + soft halo spill into dst. */
static void vol_oem_draw_fill(uint8_t* dst, const uint8_t* base, int level, int max,
                              int idx_dark, int idx_edge, int idx_cream, int idx_pale)
{
    memcpy(dst, base, VOL_W * VOL_H);
    if (level <= 0 || max <= 0)
        return;
    const int inner_w = VOL_BAR_W - 4; /* 442 px between left/right bezels + 1 px inset */
    const int clamped = level > max ? max : level;
    int fill = (int)((double)inner_w * clamped / max + 0.5);
    if (fill < 3)
        fill = 3;
    if (fill > inner_w)
        fill = inner_w;

    /* Vertical gold intensity profile across the 15 fill rows (bry = 2..16, dy = 0..14) matching 0x1700f37f:
     * negative = blend with VOL_DARK (smooth dark-bronze top bevel), positive = blend towards VOL_PALE (bottom laser highlight). */
    static const signed char v_prof[15] = {
        -9, -7, -6, -5, -3, -2, -1, 0, 0, 0, 1, 4, 10, 16, 2
    };

    const int x_start = VOL_BAR_X + 2;
    const int x_end = x_start + fill;
    const int x_max = VOL_BAR_X + VOL_BAR_W - 2;

    for (int dy = 0; dy < 15; ++dy) {
        const int row = VOL_BAR_Y + 2 + dy;
        const int vp = v_prof[dy];
        for (int col = x_start; col < x_end; ++col) {
            const int bayer = g_vol_bayer[row & 3][col & 3];
            const int end = x_end - col; /* 1 = rightmost filled pixel */
            /* Horizontal tip glow towards warm white over the rightmost VOL_GLOW pixels */
            int glow = 0;
            if (end <= 2) {
                glow = (dy == 0) ? 10 : 16;
            } else if (end <= VOL_GLOW) {
                const double t = 1.0 - (double)(end - 2) / (double)(VOL_GLOW - 1);
                glow = (int)(16.0 * t * t + 0.5);
            }

            int index;
            if (glow >= 16 || vp >= 16) {
                index = idx_pale;
            } else if (vp < 0) {
                /* Upper shaded curve of gold bar, brightening smoothly into the glow tip */
                const int gold_w = 16 + vp; /* 7..15 */
                if (glow > 0 && bayer < glow)
                    index = idx_pale;
                else
                    index = (bayer < gold_w + (glow >> 1)) ? idx_cream : idx_dark;
            } else {
                int pale_w = vp + glow;
                if (pale_w > 16)
                    pale_w = 16;
                index = (bayer < pale_w) ? idx_pale : idx_cream;
            }
            dst[row * VOL_W + col] = (uint8_t)((15 << 4) | index);
        }

        /* Soft incandescent halo spilling VOL_HALO px right of the tip into the dark track */
        if (dy >= 1 && dy <= 14) {
            const int v_att = (dy == 1 || dy == 14) ? 10 : 16;
            for (int s = 0; s < VOL_HALO; ++s) {
                const int col = x_end + s;
                if (col >= x_max)
                    break;
                const int bayer = g_vol_bayer[row & 3][col & 3];
                const int hw = ((VOL_HALO - s) * (VOL_HALO - s) * v_att) / (VOL_HALO * VOL_HALO + 4);
                if (bayer < hw) {
                    const int hi = (s <= 1) ? idx_pale : (s <= 3) ? idx_edge : idx_cream;
                    dst[row * VOL_W + col] = (uint8_t)((15 << 4) | hi);
                }
            }
        }
    }
}

#endif
