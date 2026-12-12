#include "Canvas.h"
#include "SvgDocument.h"
#include <cairomm/surface.h>
#include <cmath>
#include <stdexcept>

Canvas::Canvas(int width, int height, CairoColor background) {
  if (!std::isfinite(width) || width <= 0 || !std::isfinite(height) ||
      height <= 0) {
    throw std::invalid_argument("Canvas dimensions not correct");
  }

  surface_ = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, width,
                                         height);
  cr_ = Cairo::Context::create(surface_);

  cr_->set_source_rgb(background.red, background.green, background.blue);
  cr_->paint();
}

void Canvas::draw(const SvgDocument &doc, double opacity) {
  if (!std::isfinite(opacity) || opacity < 0.0 || opacity > 1.0) {
    throw std::invalid_argument("Opacity must be between 0.0 and 1.0");
  }
  cr_->save();

  try {
    cr_->push_group();
    try {
      doc.render(cr_, surface_->get_width(), surface_->get_height());
    } catch (...) {
      cr_->pop_group();
      throw;
    }
    cr_->pop_group_to_source();
    cr_->paint_with_alpha(opacity);

  } catch (...) {
    cr_->restore();
    throw;
  }
}

void Canvas::WriteToPng(const std::string filename) const {
  surface_->write_to_png(filename);
}
