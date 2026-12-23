/* Host unit & visual verification test for the OEM BMW NBT volume popup renderer (nbt_vol_oem.h).
 * Compile: clang -Wall -Wextra -Isrc/android_auto/decoder src/android_auto/decoder/test_vol_oem_host.c -o test_vol_oem
 * Optionally pass --ppm OUT.ppm to dump a composite visual preview simulating NVVA hardware palette + AI44 alpha.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { VOL_FIRST = 8, VOL_GOLD_DARK = 8, VOL_GOLD_MID, VOL_DARK, VOL_LIGHT, VOL_EDGE, VOL_TRACK, VOL_CREAM, VOL_PALE };
#include "nbt_panel_font.h"
#include "nbt_panel_font_cjk.h"
#include "nbt_vol_oem.h"

static int g_checks = 0, g_fails = 0;
static void expect(int ok, const char* what)
{
    ++g_checks;
    if (!ok) {
        ++g_fails;
        fprintf(stderr, "FAIL: %s\n", what);
    }
}

/* Exact copy of sub_ycrcb from nbt_decoder.c */
static void sub_ycrcb(double r, double g, double b, uint8_t out[3])
{
    const double k = 1 + 0.391 / 2.018 + 0.813 / 1.596;
    const double l = (g + 0.391 * b / 2.018 + 0.813 * r / 1.596) / k;
    const int y0 = (int)(l / 1.164 + 16.5), v0 = (int)((r - l) / 1.596 + 128.5), u0 = (int)((b - l) / 2.018 + 128.5);
    double best = 1e30;
    out[0] = 16;
    out[1] = out[2] = 128;
    for (int y = y0 - 2; y <= y0 + 2; ++y)
        for (int v = v0 - 2; v <= v0 + 2; ++v)
            for (int u = u0 - 2; u <= u0 + 2; ++u) {
                if (y < 0 || y > 255 || v < 0 || v > 255 || u < 0 || u > 255)
                    continue;
                const double ly = 1.164 * (y - 16), R = 1.596 * (v - 128) + ly,
                             G = -0.391 * (u - 128) + ly + -0.813 * (v - 128), B = 2.018 * (u - 128) + ly;
                if (R < 0 || R >= 256 || G < 0 || G >= 256 || B < 0 || B >= 256)
                    continue;
                const double e = ((int)R - r) * ((int)R - r) + ((int)G - g) * ((int)G - g) + ((int)B - b) * ((int)B - b);
                if (e < best) {
                    best = e;
                    out[0] = (uint8_t)y;
                    out[1] = (uint8_t)v;
                    out[2] = (uint8_t)u;
                }
            }
}

/* Simulate OnSubPicturePalette + NVVAOutputSurfacePutBitsIndexed byte order swap */
static void hw_palette_to_disp_rgb(const uint8_t ycrcb[3], uint8_t disp[3])
{
    const double ly = 1.164 * (ycrcb[0] - 16);
    const double R = 1.596 * (ycrcb[1] - 128) + ly;
    const double G = -0.391 * (ycrcb[2] - 128) + ly - 0.813 * (ycrcb[1] - 128);
    const double B = 2.018 * (ycrcb[2] - 128) + ly;
    const uint8_t mem0 = (uint8_t)(int)R;
    const uint8_t mem1 = (uint8_t)(int)G;
    const uint8_t mem2 = (uint8_t)(int)B;
    /* PutBitsIndexed reads little-endian 0xAARRGGBB -> [B, G, R, A] */
    disp[0] = mem2;
    disp[1] = mem1;
    disp[2] = mem0;
}

static int find_cjk(unsigned cp)
{
    int lo = 0, hi = PANEL_CJK_COUNT - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (panel_cjk_glyphs[mid].cp == cp)
            return mid;
        if (panel_cjk_glyphs[mid].cp < cp)
            lo = mid + 1;
        else
            hi = mid - 1;
    }
    return -1;
}

static void draw_label(uint8_t* cov, const char* t, int x, int top)
{
    memset(cov, 0, VOL_W * VOL_H);
    while (*t) {
        const unsigned char c0 = (unsigned char)*t;
        int adv = 0, left = 0, gw = 0, is_cjk = 0;
        const unsigned char* bits = 0;
        if (c0 >= 0xE0 && t[1] && t[2]) {
            const unsigned cp = ((unsigned)(c0 & 0x0F) << 12) | ((unsigned)((unsigned char)t[1] & 0x3F) << 6) |
                                ((unsigned)((unsigned char)t[2] & 0x3F));
            t += 3;
            const int ci = find_cjk(cp);
            if (ci >= 0) {
                adv = panel_cjk_glyphs[ci].advance;
                left = panel_cjk_glyphs[ci].left;
                gw = panel_cjk_glyphs[ci].width;
                bits = panel_cjk_bits + panel_cjk_glyphs[ci].offset;
                is_cjk = 1;
            }
        } else {
            const unsigned c = (unsigned char)*t++;
            const int g = (c >= 32 && c <= 126) ? (int)(c - 32) : 0;
            adv = panel_glyphs[g].advance;
            left = panel_glyphs[g].left;
            gw = panel_glyphs[g].width;
            bits = panel_bits + panel_glyphs[g].offset;
        }
        if (bits) {
            const int passes = is_cjk ? 1 : 2;
            for (int pass = 0; pass < passes; ++pass) {
                for (int row = 0; row < PANEL_FONT_HEIGHT; ++row)
                    for (int col = 0; col < gw; ++col) {
                        const int px = x + left + pass + col, py = top + row;
                        if (px >= 0 && px < VOL_W && py >= 0 && py < VOL_H && bits[row * gw + col] > cov[py * VOL_W + px])
                            cov[py * VOL_W + px] = bits[row * gw + col];
                    }
            }
        }
        x += adv;
    }
}

int main(int argc, char** argv)
{
    /* 1. Verify hardware palette round-trip stays within +/- 1 per channel with R/B swap */
    uint8_t hw_disp[16][3];
    memset(hw_disp, 0, sizeof(hw_disp));
    for (int k = 0; k < VOL_COLORS; ++k) {
        uint8_t ycrcb[3];
        sub_ycrcb(g_vol_rgb[k][2], g_vol_rgb[k][1], g_vol_rgb[k][0], ycrcb);
        hw_palette_to_disp_rgb(ycrcb, hw_disp[VOL_FIRST + k]);
        for (int ch = 0; ch < 3; ++ch) {
            const int diff = abs((int)hw_disp[VOL_FIRST + k][ch] - (int)g_vol_rgb[k][ch]);
            expect(diff <= 2, "palette channel error <= 2");
        }
    }
    /* Champagne gold stops must be warm gold (R > B) and monotonically brightening */
    expect(hw_disp[VOL_CREAM][0] > hw_disp[VOL_CREAM][2] + 60, "VOL_CREAM renders warm gold, not blue");
    expect(hw_disp[VOL_GOLD_DARK][0] < hw_disp[VOL_GOLD_MID][0] && hw_disp[VOL_GOLD_MID][0] < hw_disp[VOL_CREAM][0],
           "gold 3D gradient stops brighten monotonically");

    /* 2. Render active + muted + edge cases */
    static uint8_t text_cov[VOL_W * VOL_H];
    static uint8_t base_unmuted[VOL_W * VOL_H], base_muted[VOL_W * VOL_H], px[VOL_W * VOL_H];

    draw_label(text_cov, "\xe5\xa8\xb1\xe4\xb9\x90", VOL_TEXT_X, VOL_TEXT_TOP); /* 娱乐 */
    vol_oem_build_base(base_unmuted, text_cov, 0, VOL_DARK, VOL_LIGHT, VOL_EDGE, VOL_TRACK, VOL_PALE);
    vol_oem_build_base(base_muted, text_cov, 1, VOL_DARK, VOL_LIGHT, VOL_EDGE, VOL_TRACK, VOL_PALE);

    /* Unmuted & muted bases must differ in the speaker region */
    int spk_diff = 0;
    for (int y = VOL_ICON_Y; y < VOL_ICON_Y + VOL_ICON_H; ++y)
        for (int x = VOL_ICON_X; x < VOL_ICON_X + VOL_ICON_W; ++x)
            if (base_unmuted[y * VOL_W + x] != base_muted[y * VOL_W + x])
                ++spk_diff;
    expect(spk_diff > 40, "muted speaker differs clearly from unmuted speaker");

    /* Panel body must be uniform smooth satin glass with zero Bayer checkerboard dithering */
    int dither_flips = 0;
    for (int y = 40; y < 80; ++y)
        for (int x = 220; x < 560; ++x)
            if (base_unmuted[y * VOL_W + x] != base_unmuted[y * VOL_W + x - 1])
                ++dither_flips;
    expect(dither_flips == 0, "panel body has zero checkerboard dithering");

    /* Edge cases: level 0, max 0, level > max */
    vol_oem_draw_fill(px, base_unmuted, 0, 100, VOL_GOLD_DARK, VOL_GOLD_MID, VOL_CREAM, VOL_PALE);
    expect(memcmp(px, base_unmuted, sizeof(px)) == 0, "level 0 leaves track empty");
    vol_oem_draw_fill(px, base_unmuted, 50, 0, VOL_GOLD_DARK, VOL_GOLD_MID, VOL_CREAM, VOL_PALE);
    expect(memcmp(px, base_unmuted, sizeof(px)) == 0, "max 0 is safely ignored");
    vol_oem_draw_fill(px, base_unmuted, 150, 100, VOL_GOLD_DARK, VOL_GOLD_MID, VOL_CREAM, VOL_PALE);
    expect((px[(VOL_BAR_Y + 10) * VOL_W + (VOL_BAR_X + VOL_BAR_W - 3)] & 15) == VOL_PALE, "level > max clamps to full bar with glow tip");

    /* Mid-level 62%: verify 4-stop vertical gold gradient, bottom laser line, glow tip, and empty right track */
    vol_oem_draw_fill(px, base_unmuted, 62, 100, VOL_GOLD_DARK, VOL_GOLD_MID, VOL_CREAM, VOL_PALE);
    expect((px[(VOL_BAR_Y + 3) * VOL_W + (VOL_BAR_X + 60)] & 15) == VOL_GOLD_DARK, "top bar bevel is VOL_GOLD_DARK");
    expect((px[(VOL_BAR_Y + 5) * VOL_W + (VOL_BAR_X + 60)] & 15) == VOL_GOLD_MID, "mid bar transition is VOL_GOLD_MID");
    expect((px[(VOL_BAR_Y + 10) * VOL_W + (VOL_BAR_X + 60)] & 15) == VOL_CREAM, "mid bar body is champagne gold");
    expect((px[(VOL_BAR_Y + 15) * VOL_W + (VOL_BAR_X + 60)] & 15) == VOL_PALE, "bottom laser highlight line is VOL_PALE");
    expect((px[(VOL_BAR_Y + 10) * VOL_W + (VOL_BAR_X + 420)] & 15) == VOL_TRACK, "unfilled right track remains black");

    /* Optional PPM render dump for visual inspection (3 stacked bars: 62% 娱乐, 35% 电话, 0% muted 导航) */
    if (argc == 3 && !strcmp(argv[1], "--ppm")) {
        const int pad = 16, cw = VOL_W + pad * 2, ch = VOL_H * 3 + pad * 4;
        uint8_t* img = (uint8_t*)malloc((size_t)cw * ch * 3);
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) {
                /* Subtle dark navy map-like backdrop to verify translucent glass blending */
                const int stripe = ((x + y) / 28) & 1;
                img[(y * cw + x) * 3 + 0] = (uint8_t)(24 + stripe * 8);
                img[(y * cw + x) * 3 + 1] = (uint8_t)(30 + stripe * 10);
                img[(y * cw + x) * 3 + 2] = (uint8_t)(40 + stripe * 12);
            }
        const char* labels[3] = {"\xe5\xa8\xb1\xe4\xb9\x90", "\xe7\x94\xb5\xe8\xaf\x9d", "\xe5\xaf\xbc\xe8\x88\xaa"};
        const int levels[3] = {62, 35, 0};
        const int muteds[3] = {0, 0, 1};
        for (int k = 0; k < 3; ++k) {
            draw_label(text_cov, labels[k], VOL_TEXT_X, VOL_TEXT_TOP);
            vol_oem_build_base(base_unmuted, text_cov, muteds[k], VOL_DARK, VOL_LIGHT, VOL_EDGE, VOL_TRACK, VOL_PALE);
            vol_oem_draw_fill(px, base_unmuted, levels[k], 100, VOL_GOLD_DARK, VOL_GOLD_MID, VOL_CREAM, VOL_PALE);
            const int oy = pad + k * (VOL_H + pad);
            for (int y = 0; y < VOL_H; ++y)
                for (int x = 0; x < VOL_W; ++x) {
                    const uint8_t b = px[y * VOL_W + x];
                    const int a = b >> 4, idx = b & 15;
                    if (!a)
                        continue;
                    uint8_t* d = &img[((oy + y) * cw + (pad + x)) * 3];
                    for (int ch_i = 0; ch_i < 3; ++ch_i)
                        d[ch_i] = (uint8_t)((hw_disp[idx][ch_i] * a + d[ch_i] * (15 - a) + 7) / 15);
                }
        }
        FILE* f = fopen(argv[2], "wb");
        if (f) {
            fprintf(f, "P6\n%d %d\n255\n", cw, ch);
            fwrite(img, 1, (size_t)cw * ch * 3, f);
            fclose(f);
        }
        free(img);
    }

    printf("%d of %d checks passed\n", g_checks - g_fails, g_checks);
    return g_fails ? 1 : 0;
}
