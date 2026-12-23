/* OEM BMW NBT volume popup renderer for libnmsdk AI44 subpictures (608 x 91).
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Geometry matches BMW NBT hmivolumeindicatorpopup.pba / views.pbvs (608x91 panel at y=280 on 1280x480,
 * 446x20 recessed track at x=108 y=14, speaker icon at x=56 y=13, channel label at x=108 y=46).
 * Uses 8 dedicated palette indices (VOL_GOLD_DARK..VOL_PALE, 8..15) with zero dithering so the satin
 * glass panel, 4-stop 3D champagne-gold bar, glowing tip, speaker icon, and label stay completely smooth.
 */
#ifndef NBT_VOL_OEM_H
#define NBT_VOL_OEM_H

#include <stdint.h>
#include <string.h>

enum {
    VOL_W = 608,
    VOL_H = 91,
    VOL_COLORS = 8,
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
    VOL_ICON_W = 28,
    VOL_ICON_H = 28,
    VOL_TEXT_X = 108,
    VOL_TEXT_TOP = 46,
    VOL_GLOW = 4,
    VOL_HALO = 2
};

/* Target display RGB for palette indices VOL_GOLD_DARK..VOL_PALE (8..15).
 * Pass (b, g, r) into sub_ycrcb() to compensate for OnSubPicturePalette vs PutBitsIndexed byte order. */
static const unsigned char g_vol_rgb[VOL_COLORS][3] = {
    {122, 104, 78},   /* VOL_GOLD_DARK: shaded bronze-gold upper curve of 3D bar & outer halo */
    {178, 153, 112},  /* VOL_GOLD_MID:  mid-tone champagne gold transition */
    {34, 37, 40},     /* VOL_DARK:      smooth satin charcoal glass panel body (also notice bg) */
    {116, 120, 122},  /* VOL_LIGHT:     OEM chrome top edge, rim, and 33% AA step (34->116->198->255) */
    {198, 201, 203},  /* VOL_EDGE:      crisp silver slider bezel and 67% AA step */
    {6, 8, 10},       /* VOL_TRACK:     recessed black track groove, 1 px outer rim, drop shadow */
    {226, 194, 140},  /* VOL_CREAM:     OEM BMW warm champagne gold volume fill */
    {255, 249, 232},  /* VOL_PALE:      incandescent tip, bottom laser highlight, speaker, text */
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

/* 4x4 supersampled coverage (0..16) of the OEM BMW speaker icon (28x28 box, matching 0x170104af).
 * When muted, a diagonal slash cuts across with a clean knockout gap around the slash. */
static int vol_oem_speaker_cover(int ix, int iy, int muted)
{
    static const double pts[][2] = {
        {3.5, 9.5}, {10.5, 9.5}, {22.5, 2.5}, {22.5, 25.5}, {10.5, 18.5}, {3.5, 18.5}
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
                const double sd2 = vol_seg_dist2(x, y, 2.0, 26.0, 25.5, 3.5);
                if (sd2 <= 1.2 * 1.2)
                    on_slash = 1;
                else if (sd2 <= 2.9 * 2.9)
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
            if (!on_body && vol_seg_dist2(x, y, 10.5, 9.5, 10.5, 18.5) <= 1.05 * 1.05)
                on_body = 1;
            if (on_body)
                ++hit;
        }
    }
    return hit;
}

/* 4x4 supersampled coverage (0..16) of the rounded metallic card (x=1..606, y=1..86, r=4). */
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

/* Build the static OEM volume popup base (smooth satin glass panel + chrome top edge + recessed track + speaker + text).
 * text_cov is VOL_W * VOL_H grayscale glyph coverage (0..255). */
static void vol_oem_build_base(uint8_t* dst, const uint8_t* text_cov, int muted,
                               int idx_dark, int idx_light, int idx_edge, int idx_track, int idx_pale)
{
    for (int row = 0; row < VOL_H; ++row) {
        for (int col = 0; col < VOL_W; ++col) {
            int index = idx_dark;
            int alpha = 0;

            /* Soft outer drop shadow (rows 0 and 87..90 matching 0x17010368) */
            if (row >= VOL_H - 4) {
                const int d = row - (VOL_H - 4);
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
                if (cover > inner1) {
                    /* Crisp 1 px dark outer bevel with smooth AA rounded corners */
                    index = idx_track;
                    alpha = 14;
                } else if (row == 2 || row == 3) {
                    /* Signature BMW NBT smooth 2 px satin chrome top bar (zero dithering) */
                    index = idx_light;
                    alpha = 14;
                } else if (row == VOL_H - 5) {
                    /* Bottom 1 px dark inner rim */
                    index = idx_track;
                    alpha = 14;
                } else if (inner1 > inner2 && row > 3 && row < VOL_H - 5) {
                    /* Crisp 1 px satin metallic left/right rim */
                    index = idx_light;
                    alpha = 13;
                } else {
                    /* Smooth uniform satin charcoal glass body (~87% opacity, matching 0x17010368) */
                    index = idx_dark;
                    alpha = 13;
                }
                alpha = (alpha * cover + 8) / 16;
                if (alpha > 15)
                    alpha = 15;
            }

            /* Recessed slider track (446 x 20 at x=108, y=14) */
            const int bx = col - VOL_BAR_X, bry = row - VOL_BAR_Y;
            if (bx >= 0 && bx < VOL_BAR_W && bry >= 0 && bry < VOL_BAR_H) {
                alpha = 15;
                if (bry == 0 || bry == VOL_BAR_H - 1) {
                    index = (bx == 0 || bx == VOL_BAR_W - 1) ? idx_light : idx_edge;
                } else if (bx == 0 || bx == VOL_BAR_W - 1) {
                    index = idx_edge;
                } else if (bry == 1 || bry == VOL_BAR_H - 2) {
                    /* Smooth recessed top/bottom shadow bevel */
                    index = idx_dark;
                } else {
                    /* Pitch-black recessed groove (16 px tall) */
                    index = idx_track;
                }
            }

            /* Smooth 4-level anti-aliased speaker icon (28 x 28 at x=56, y=13) */
            const int ix = col - VOL_ICON_X, iy = row - VOL_ICON_Y;
            if (ix >= 0 && ix < VOL_ICON_W && iy >= 0 && iy < VOL_ICON_H) {
                const int sc = vol_oem_speaker_cover(ix, iy, muted);
                if (sc >= 13) {
                    index = idx_pale;
                    alpha = 15;
                } else if (sc >= 8) {
                    index = idx_edge;
                    alpha = 15;
                } else if (sc >= 3) {
                    index = idx_light;
                    alpha = 14;
                }
            }

            /* Smooth 4-level anti-aliased label text (left-aligned under track) */
            const unsigned tc = text_cov[row * VOL_W + col];
            if (tc >= 190) {
                index = idx_pale;
                alpha = 15;
            } else if (tc >= 115) {
                index = idx_edge;
                alpha = 15;
            } else if (tc >= 45) {
                index = idx_light;
                alpha = 14;
            }

            dst[row * VOL_W + col] = alpha ? (uint8_t)((alpha << 4) | index) : 0;
        }
    }
}

/* Render dither-free 4-stop OEM champagne-gold 3D fill + bottom laser highlight + smooth glowing tip & halo. */
static void vol_oem_draw_fill(uint8_t* dst, const uint8_t* base, int level, int max,
                              int idx_gold_dark, int idx_gold_mid, int idx_cream, int idx_pale)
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

    /* Base vertical tone across the 15 fill rows (bry = 2..16, dy = 0..14) matching 0x1700f37f:
     * 0 = VOL_GOLD_DARK, 1 = VOL_GOLD_MID, 2 = VOL_CREAM, 3 = VOL_PALE (bottom laser highlight at dy=13). */
    static const unsigned char v_tier[15] = {
        0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 3, 2
    };
    const int ramp[4] = {idx_gold_dark, idx_gold_mid, idx_cream, idx_pale};

    const int x_start = VOL_BAR_X + 2;
    const int x_end = x_start + fill;
    const int x_max = VOL_BAR_X + VOL_BAR_W - 2;

    for (int dy = 0; dy < 15; ++dy) {
        const int row = VOL_BAR_Y + 2 + dy;
        const int base_t = v_tier[dy];
        for (int col = x_start; col < x_end; ++col) {
            const int end = x_end - col; /* 1 = rightmost filled pixel */
            int tier = base_t;
            /* Sleek 2 px incandescent end cap with clean 2 px warm lead-in (zero stair-stepping) */
            if (end <= 2) {
                tier = (dy == 0) ? 2 : 3;
            } else if (end <= VOL_GLOW && tier < 2) {
                tier += 1;
            }
            dst[row * VOL_W + col] = (uint8_t)((15 << 4) | ramp[tier]);
        }

        /* Subtle 2 px warm halo spilling right of the tip over the black track (zero dots) */
        for (int s = 0; s < VOL_HALO; ++s) {
            const int col = x_end + s;
            if (col >= x_max)
                break;
            int ht = -1;
            if (s == 0 && dy >= 1 && dy <= 14)
                ht = 1;
            else if (s == 1 && dy >= 2 && dy <= 13)
                ht = 0;
            if (ht >= 0)
                dst[row * VOL_W + col] = (uint8_t)((15 << 4) | ramp[ht]);
        }
    }
}

#endif
