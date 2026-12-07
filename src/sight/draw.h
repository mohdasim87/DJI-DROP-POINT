// sight/draw.h
//
// Clipped drawing primitives for I420 frames. All functions clip to the
// frame; chroma is written for every covered 2x2 block so colour stays
// correct at odd pixel offsets. Coordinates are pixels, origin top-left,
// y growing down.
#pragma once

#include <string>

#include "frame.h"

namespace droppoint::sight {

void Fill(Frame& f, const Color& c);
void FillRect(Frame& f, int x, int y, int w, int h, const Color& c);
void Line(Frame& f, int x0, int y0, int x1, int y1, int thickness, const Color& c);
void Circle(Frame& f, int cx, int cy, int r, int thickness, const Color& c);
void FilledCircle(Frame& f, int cx, int cy, int r, const Color& c);
void FilledTriangle(Frame& f, int x0, int y0, int x1, int y1, int x2, int y2, const Color& c);

// Bitmap text, 8x8 glyphs magnified `scale` times (scale >= 1). Non-printable
// or out-of-range characters render as spaces. Returns nothing; use
// TextWidth to pre-measure.
void Text(Frame& f, int x, int y, int scale, const std::string& s, const Color& c);
int TextWidth(int scale, const std::string& s);
constexpr int kGlyphPx = 8;

}  // namespace droppoint::sight
