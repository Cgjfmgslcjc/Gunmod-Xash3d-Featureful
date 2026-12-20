// SPDX-License-Identifier: BSD-3-Clause
// Android/POSIX system font backend for FreeVGUI.
// Uses stb_truetype (public domain) to rasterise Android's bundled Roboto fonts.
#include "platform/common/font.h"
#include "vgui_internal.h"
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

using namespace vgui;

class FontPlat_Posix : public BaseFontPlat
{
public:
    FontPlat_Posix() : name(nullptr), tall(0), wide(0), weight(0), rotation(0.0f),
        italic(false), underline(false), strikeout(false), symbol(false),
        scale(1.0f), ascent(0), height(0), maxCharWidth(0)
    {
        memset(&info, 0, sizeof(info));
    }

    ~FontPlat_Posix() override { delete[] name; }

    static FontPlat_Posix *Create(const char *fontName, int fontTall, int fontWide,
        float fontRotation, int fontWeight, bool fontItalic, bool fontUnderline,
        bool fontStrikeout, bool fontSymbol)
    {
        if (!fontName || fontTall <= 0) return nullptr;
        FontPlat_Posix *font = new FontPlat_Posix();
        if (!font) return nullptr;
        if (!font->init(fontName, fontTall, fontWide, fontRotation, fontWeight,
            fontItalic, fontUnderline, fontStrikeout, fontSymbol))
        {
            delete font;
            return nullptr;
        }
        return font;
    }

    bool init(const char *fontName, int fontTall, int fontWide, float fontRotation,
        int fontWeight, bool fontItalic, bool fontUnderline, bool fontStrikeout, bool fontSymbol)
    {
        name = vgui_strdup(fontName);
        if (!name) return false;
        tall = fontTall; wide = fontWide; rotation = fontRotation; weight = fontWeight;
        italic = fontItalic; underline = fontUnderline; strikeout = fontStrikeout; symbol = fontSymbol;

        // Prefer Android's full CJK collection: unlike Roboto, it contains
        // Chinese ideographs as well as Latin glyphs. TTC face zero is the
        // regular sans face on Android's Noto CJK installations.
        const char *paths[] = {
            (weight >= 600) ? "/system/fonts/NotoSansCJK-Bold.ttc" : "/system/fonts/NotoSansCJK-Regular.ttc",
            "/system/fonts/NotoSansSC-Regular.otf",
            "/system/fonts/NotoSansCJKsc-Regular.otf",
            (weight >= 600) ? "/system/fonts/Roboto-Bold.ttf" : "/system/fonts/Roboto-Regular.ttf",
            "/system/fonts/Roboto-Regular.ttf",
            "/system/fonts/NotoSans-Regular.ttf",
            "/system/fonts/DroidSans.ttf",
            nullptr
        };
        for (int i = 0; paths[i]; ++i)
        {
            FILE *file = fopen(paths[i], "rb");
            if (!file) continue;
            if (fseek(file, 0, SEEK_END) != 0) { fclose(file); continue; }
            long length = ftell(file);
            if (length <= 0 || fseek(file, 0, SEEK_SET) != 0) { fclose(file); continue; }
            fontData.resize((size_t)length);
            size_t read = fread(fontData.data(), 1, fontData.size(), file);
            fclose(file);
            if (read != fontData.size()) { fontData.clear(); continue; }
            if (stbtt_InitFont(&info, fontData.data(), stbtt_GetFontOffsetForIndex(fontData.data(), 0)))
                break;
            fontData.clear();
        }
        if (fontData.empty()) return false;

        scale = stbtt_ScaleForPixelHeight(&info, (float)tall);
        int descent = 0, lineGap = 0;
        stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);
        ascent = (int)(ascent * scale + 0.5f);
        height = tall;
        maxCharWidth = wide > 0 ? wide : tall * 2;
        return true;
    }

    bool equals(const char *n, int t, int w, float r, int wt, bool it, bool un,
        bool st, bool sy) override
    {
        return n && !strcmp(name, n) && tall == t && wide == w && rotation == r &&
            weight == wt && italic == it && underline == un && strikeout == st && symbol == sy;
    }

    void getCharABCwide(int ch, int &a, int &b, int &c) override
    {
        int advance = 0, bearing = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        stbtt_GetCodepointHMetrics(&info, ch, &advance, &bearing);
        stbtt_GetCodepointBitmapBox(&info, ch, scale, scale, &x0, &y0, &x1, &y1);
        a = (int)(bearing * scale + 0.5f);
        b = x1 - x0;
        c = (int)(advance * scale + 0.5f) - a - b;
        if (ch == ' ') { a = 0; b = 0; c = (int)(advance * scale + 0.5f); }
    }

    void getCharRGBA(int ch, int rgbaX, int rgbaY, int rgbaWide, int rgbaTall,
        unsigned char *rgba) override
    {
        if (!rgba || fontData.empty()) return;
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        stbtt_GetCodepointBitmapBox(&info, ch, scale, scale, &x0, &y0, &x1, &y1);
        int advance = 0, bearing = 0;
        stbtt_GetCodepointHMetrics(&info, ch, &advance, &bearing);
        int bearingPx = (int)(bearing * scale + 0.5f);
        // The atlas cell starts at the glyph's ink left edge; the surface applies ABC's A bearing when drawing.
        int drawX = rgbaX;
        int drawY = rgbaY + ascent + y0;
        int bitmapW = 0, bitmapH = 0, xoff = 0, yoff = 0;
        unsigned char *bitmap = stbtt_GetCodepointBitmap(&info, scale, scale, ch,
            &bitmapW, &bitmapH, &xoff, &yoff);
        if (bitmap)
        {
            for (int y = 0; y < bitmapH; ++y)
                for (int x = 0; x < bitmapW; ++x)
                {
                    int dx = drawX + x, dy = drawY + y;
                    if (dx < 0 || dy < 0 || dx >= rgbaWide || dy >= rgbaTall) continue;
                    unsigned char *dst = &rgba[(dy * rgbaWide + dx) * 4];
                    dst[0] = dst[1] = dst[2] = 255;
                    dst[3] = bitmap[y * bitmapW + x];
                }
            stbtt_FreeBitmap(bitmap, nullptr);
        }
        if (underline)
        {
            int a, b, c; getCharABCwide(ch, a, b, c);
            int start = rgbaX, end = rgbaX + a + b + c;
            int y = rgbaY + (height > 2 ? height - 2 : 0);
            for (int x = start; x < end && x < rgbaWide; ++x)
                if (x >= 0 && y >= 0 && y < rgbaTall)
                {
                    unsigned char *dst = &rgba[(y * rgbaWide + x) * 4];
                    dst[0] = dst[1] = dst[2] = dst[3] = 255;
                }
        }
    }

    int getTall() override { return height; }
    int getWide() override { return maxCharWidth; }
    void drawSetTextFont(SurfacePlat *) override {}

private:
    char *name;
    int tall, wide, weight;
    float rotation;
    bool italic, underline, strikeout, symbol;
    std::vector<unsigned char> fontData;
    stbtt_fontinfo info;
    float scale;
    int ascent, height, maxCharWidth;
};

BaseFontPlat *vgui::FontPlat_CreateSystem(const char *name, int tall, int wide,
    float rotation, int weight, bool italic, bool underline, bool strikeout, bool symbol)
{
    return FontPlat_Posix::Create(name, tall, wide, rotation, weight, italic,
        underline, strikeout, symbol);
}
