#pragma once

#include <cairomm/context.h>
#include <cairomm/refptr.h>
#include <glib-object.h>
#include <librsvg/rsvg.h>
#include <memory>
#include <string_view>


class SvgDocument {
public:
  explicit SvgDocument(std::string_view svg);
  ~SvgDocument();

  SvgDocument(SvgDocument &&) noexcept;
  SvgDocument &operator=(SvgDocument &&) noexcept;

  SvgDocument(SvgDocument &) = delete;
  SvgDocument &operator=(SvgDocument &) = delete;

  void render(const Cairo::RefPtr<Cairo::Context> &cr, double width,
              double height) const;

private:

  struct Impl;

  std::unique_ptr<Impl> Impl_;
};
