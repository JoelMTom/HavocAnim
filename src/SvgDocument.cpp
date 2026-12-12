#include "SvgDocument.h"
#include <cassert>
#include <cmath>
#include <glib.h>
#include <glibconfig.h>
#include <librsvg/rsvg.h>
#include <memory>
#include <stdexcept>

namespace {
struct HandleDeleter {
  void operator()(RsvgHandle *handle) const noexcept { g_object_unref(handle); }
};
struct ErrorHandleDeleter {
  void operator()(GError *error) { g_error_free(error); }
};

using HandlePtr = std::unique_ptr<RsvgHandle, HandleDeleter>;
using ErrorPtr = std::unique_ptr<GError, ErrorHandleDeleter>;

} // namespace

struct SvgDocument::Impl {
  HandlePtr handle;
};

SvgDocument::SvgDocument(std::string_view svg)
    : Impl_(std::make_unique<Impl>()) {
  if (svg.empty()) {
    throw std::invalid_argument("SVG must not be empty");
  }
  ErrorPtr error;
  Impl_->handle.reset(
      rsvg_handle_new_from_data(reinterpret_cast<const guint8 *>(svg.data()),
                                svg.size(), std::out_ptr(error)));

  if (!Impl_->handle) {
    throw std::runtime_error(error ? error->message : "Invalid SVG");
  }
}
SvgDocument::~SvgDocument() = default;

SvgDocument::SvgDocument(SvgDocument &&) noexcept = default;
SvgDocument &SvgDocument::operator=(SvgDocument &&) noexcept = default;

void SvgDocument::render(const Cairo::RefPtr<Cairo::Context> &cr, double width,
                         double height) const {
  assert(Impl_->handle != nullptr);

  if (!cr || !std::isfinite(width) || !std::isfinite(height) || width <= 0.0 ||
      height <= 0.0) {
    throw std::invalid_argument("Invalid SVG rendering target");
  }

  ErrorPtr error;
  const RsvgRectangle viewport = {0.0, 0.0, width, height};
  const gboolean success = rsvg_handle_render_document(
      Impl_->handle.get(), cr->cobj(), &viewport, std::out_ptr(error));
  if (!success) {
    throw std::runtime_error(error ? error->message : "SVG rendering failed");
  }
}
