#pragma once

#include <cairomm/context.h>
#include <cairomm/refptr.h>
#include <cairomm/surface.h>

class SvgDocument;

struct CairoColor {
  double red;
  double blue;
  double green;
};

class Canvas {
  public:
    Canvas(int width, int height, CairoColor background);

    void draw(const SvgDocument& doc, double opacity = 1.0);
    void WriteToPng(const std::string filename) const;

private:
  Cairo::RefPtr<Cairo::ImageSurface> surface_;
  Cairo::RefPtr<Cairo::Context> cr_;
};
