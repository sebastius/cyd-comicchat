#include "font.h"
#include <TFT_eSPI.h>

static const FontGlyph *glyphOf(const FontDef &f, char c) {
  uint8_t u = (uint8_t)c;
  if (u < f.first || u > f.last) u = '?';
  return &f.glyphs[u - f.first];
}

int fontLineH(uint8_t font) { return FONTS[font].lineH; }

int fontWidth(uint8_t font, const char *s, int n) {
  const FontDef &f = FONTS[font];
  uint32_t w = 0;
  for (int i = 0; s[i] && (n < 0 || i < n); i++) w += glyphOf(f, s[i])->adv;
  return (w + 15) / 16;
}

static inline uint16_t blend(uint16_t bg, uint16_t fg, int a) {   // a = 0..15
  if (a >= 15) return fg;
  int r = ((bg >> 11) * (15 - a) + (fg >> 11) * a) / 15;
  int g = (((bg >> 5) & 63) * (15 - a) + ((fg >> 5) & 63) * a) / 15;
  int b = ((bg & 31) * (15 - a) + (fg & 31) * a) / 15;
  return (r << 11) | (g << 5) | b;
}

void fontDraw(TFT_eSprite &s, uint8_t font, const char *text, int x, int y, uint16_t color, int n) {
  const FontDef &f = FONTS[font];
  uint32_t pen = (uint32_t)x * 16;
  int W = s.width(), H = s.height();
  for (int i = 0; text[i] && (n < 0 || i < n); i++) {
    const FontGlyph *g = glyphOf(f, text[i]);
    int gx = (int)(pen / 16) + g->dx, gy = y + g->dy;
    const uint8_t *bits = f.bits + g->off;
    for (int yy = 0; yy < g->h; yy++) {
      int py = gy + yy;
      if (py < 0 || py >= H) continue;
      for (int xx = 0; xx < g->w; xx++) {
        int k = yy * g->w + xx;
        int a = (k & 1) ? (bits[k >> 1] & 15) : (bits[k >> 1] >> 4);
        if (!a) continue;
        int px = gx + xx;
        if (px < 0 || px >= W) continue;
        s.drawPixel(px, py, a >= 15 ? color : blend(s.readPixel(px, py), color, a));
      }
    }
    pen += g->adv;
  }
}
