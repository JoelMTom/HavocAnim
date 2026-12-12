#include "Canvas.h"
#include "SvgDocument.h"
#include "glib-object.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <ostream>
#include <stdexcept>
#include <vector>
// #include "SVGRenderer.h"

extern "C" {

#include <cairo.h>
#include <glib.h>
#include <libavcodec/avcodec.h>
#include <libavcodec/codec.h>
#include <libavcodec/packet.h>
#include <libavformat/avformat.h>
#include <libavformat/avio.h>
#include <libavutil/avutil.h>
#include <libavutil/error.h>
#include <libavutil/frame.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libavutil/pixfmt.h>
#include <libavutil/rational.h>
#include <librsvg/rsvg.h>
#include <libswscale/swscale.h>
#include <libxml/parser.h>
#include <libxml/tree.h>
}

constexpr int width = 1280;
constexpr int height = 720;
constexpr int fps = 30;
constexpr int total_frames = 120;

using images_t = std::vector<std::string>;

namespace fs = std::filesystem;

double smooth(double t) {
  t = std::clamp(t, 0.0, 1.0);
  return t * t * (3.0 - 2.0 * t);
}

std::string createSVG(double t) {
  double progress = smooth(t);

  double x = 150 + 980 * progress;
  double y = height / 2.0;

  double angle = 360 * progress;

  double scale = 0.5 + 0.5 * progress;

  char svg[4096];

  std::snprintf(svg, sizeof(svg), R"svg(
  <svg xmlns = "http://www.w3.org/2000/svg"
    width = "%d" height = "%d"
    viewBox = "0 0 %d %d">
    <rect width = "100%%" height = "100%%" fill = "#111827"/>
    <g transform="translate(%.3f %.3f) rotate(%.3f) scale(%.3f)">
        <rect x = "-60" y = "-60" width = "120" height = "120" rx = "20" fill = "#3b82f6"/>
        <circle cx = "0"  cy = "0" r = "25"  fill = "white"/>
    </g>
  </svg>
  )svg",
                width, height, width, height, x, y, angle, scale);

  return std::string(svg);
}

void renderSVG(const std::string &svg, const std::string &filename) {
  GError *error = nullptr;
  RsvgHandle *handle = rsvg_handle_new_from_data(
      reinterpret_cast<const guint8 *>(svg.data()), svg.size(), &error);

  if (!handle) {
    std::string msg = error ? error->message : "Unknown error";
    if (error)
      g_error_free(error);
    throw std::runtime_error(msg);
  }

  cairo_surface_t *surface =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);

  cairo_t *cr = cairo_create(surface);

  RsvgRectangle viewport = {0, 0, static_cast<double>(width),
                            static_cast<double>(height)};

  gboolean success = rsvg_handle_render_document(handle, cr, &viewport, &error);

  if (!success) {
    std::string msg = error ? error->message : "SVG render failed";
    if (error)
      g_error_free(error);
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
    g_object_unref(handle);
    throw std::runtime_error(msg);
  }

  cairo_status_t status = cairo_surface_write_to_png(surface, filename.c_str());
  cairo_destroy(cr);
  cairo_surface_destroy(surface);
  g_object_unref(handle);

  if (status != CAIRO_STATUS_SUCCESS) {
    throw std::runtime_error("Cannot write PNG");
  }
}

static void check(int ret, const std::string &message) {
  if (ret < 0) {
    char error[AV_ERROR_MAX_STRING_SIZE];
    av_strerror(ret, error, sizeof(error));
    throw std::runtime_error(message + ": " + error);
  }
}

AVFrame *loadImage(const std::string &filename) {
  AVFormatContext *formatContext = nullptr;
  AVCodecContext *codecContext = nullptr;
  AVFrame *frame = av_frame_alloc();
  AVPacket *packet = av_packet_alloc();

  if (!frame || !packet) {
    throw std::runtime_error("Allocation failed");
  }

  AVFrame *result = nullptr;

  try {
    check(
        avformat_open_input(&formatContext, filename.c_str(), nullptr, nullptr),
        "Cannot open image");
    check(avformat_find_stream_info(formatContext, nullptr),
          "Cannot read image stream");

    int index = av_find_best_stream(formatContext, AVMEDIA_TYPE_VIDEO, -1, -1,
                                    nullptr, 0);

    check(index, "No image stream found");

    AVStream *stream = formatContext->streams[index];
    const AVCodec *codec = avcodec_find_decoder(stream->codecpar->codec_id);

    if (!codec) {
      throw std::runtime_error("Decoder unavailable");
    }

    codecContext = avcodec_alloc_context3(codec);
    if (!codecContext) {
      throw std::runtime_error("Decoder allocation failed");
    }

    check(avcodec_parameters_to_context(codecContext, stream->codecpar),
          "Decoder parameters");

    check(avcodec_open2(codecContext, codec, nullptr), "Cannot open decoder");

    bool decoded = false;

    while (av_read_frame(formatContext, packet) >= 0) {
      if (packet->stream_index == index) {
        check(avcodec_send_packet(codecContext, packet), "Send image packet");

        int ret = avcodec_receive_frame(codecContext, frame);
        if (ret == 0) {
          decoded = true;
          av_packet_unref(packet);
          break;
        }
        if (ret != AVERROR(EAGAIN) && ret != AVERROR_EOF) {
          check(ret, "Decode image");
        }
      }
      av_packet_unref(packet);
    }

    if (!decoded) {
      check(avcodec_send_packet(codecContext, nullptr), "Flush image decoder");
      check(avcodec_receive_frame(codecContext, frame), "Recieve image frame");
    }

    result = frame;
    frame = nullptr;
  } catch (...) {
    av_frame_free(&frame);
    av_packet_free(&packet);
    avcodec_free_context(&codecContext);
    avformat_close_input(&formatContext);
    throw;
  }
  av_packet_free(&packet);
  avcodec_free_context(&codecContext);
  avformat_close_input(&formatContext);
  return result;
}

void writePackets(AVCodecContext *codecContext, AVFormatContext *formatContext,
                  AVStream *stream, AVFrame *frame) {
  check(avcodec_send_frame(codecContext, frame), "Send video frame");

  AVPacket *packet = av_packet_alloc();
  if (!packet)
    throw std::runtime_error("Packet allocation Failed");
  try {
    while (true) {
      int ret = avcodec_receive_packet(codecContext, packet);
      if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF)
        break;
      check(ret, "Recieve encoded packer");

      av_packet_rescale_ts(packet, codecContext->time_base, stream->time_base);
      packet->stream_index = stream->index;

      check(av_interleaved_write_frame(formatContext, packet),
            "Write video packet");

      av_packet_unref(packet);
    }
  } catch (...) {
    av_packet_free(&packet);
    throw;
  }
  av_packet_free(&packet);
}

void imagesToVideo(const std::vector<std::string> &images,
                   const std::string &output, int width, int height, int fps) {
  if (images.empty() || width <= 0 || height <= 0 || width % 2 || height % 2) {
    throw std::runtime_error("Invalid input or dimensions");
  }

  AVFormatContext *formatContext = nullptr;
  AVCodecContext *codecContext = nullptr;
  AVFrame *yuvFrame = nullptr;
  SwsContext *swsContext = nullptr;
  bool isOpened = false;

  try {
    check(avformat_alloc_output_context2(&formatContext, nullptr, "mp4",
                                         output.c_str()),
          "Create output context");

    const AVCodec *codec = avcodec_find_encoder_by_name("libx264");
    if (!codec) {
      throw std::runtime_error("FFmpeg libx264 encoder unavailable");
    }

    AVStream *stream = avformat_new_stream(formatContext, codec);
    if (!stream) {
      throw std::runtime_error("Create stream failed");
    }

    codecContext = avcodec_alloc_context3(codec);

    if (!codecContext) {
      throw std::runtime_error("Encoder allocation failed");
    }

    codecContext->codec_id = codec->id;
    codecContext->codec_type = AVMEDIA_TYPE_VIDEO;
    codecContext->width = width;
    codecContext->height = height;
    codecContext->pix_fmt = AV_PIX_FMT_YUV420P;
    codecContext->time_base = AVRational{1, fps};
    codecContext->framerate = AVRational{fps, 1};
    codecContext->gop_size = fps * 2;
    codecContext->max_b_frames = 0;
    codecContext->bit_rate = 0;

    if (formatContext->oformat->flags & AVFMT_GLOBALHEADER)
      codecContext->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;

    av_opt_set(codecContext->priv_data, "preset", "medium", 0);
    av_opt_set(codecContext->priv_data, "crf", "18", 0);

    check(avcodec_open2(codecContext, codec, nullptr), "Open H.264 encoder");

    check(avcodec_parameters_from_context(stream->codecpar, codecContext),
          "Copy encoder parameters");

    stream->time_base = codecContext->time_base;

    if (!(formatContext->oformat->flags & AVFMT_NOFILE)) {
      check(avio_open(&formatContext->pb, output.c_str(), AVIO_FLAG_WRITE),
            "Open output file");
      isOpened = true;
    }

    check(avformat_write_header(formatContext, nullptr), "Write mp4 header");

    yuvFrame = av_frame_alloc();

    if (!yuvFrame) {
      throw std::runtime_error("Frame allocation failed");
    }

    yuvFrame->format = codecContext->pix_fmt;
    yuvFrame->width = codecContext->width;
    yuvFrame->height = codecContext->height;

    check(av_frame_get_buffer(yuvFrame, 32), "Allocate YUV frame");

    for (size_t i = 0; i < images.size(); ++i) {
      AVFrame *src = loadImage(images[i]);

      try {
        swsContext = sws_getCachedContext(
            swsContext, src->width, src->height,
            static_cast<AVPixelFormat>(src->format), yuvFrame->width,
            yuvFrame->height, AV_PIX_FMT_YUV420P, SWS_BICUBIC, nullptr, nullptr,
            nullptr);
        if (!swsContext) {
          throw std::runtime_error("Cannot create scaling context");
        }
        check(av_frame_make_writable(yuvFrame), "Frame not writable");
        int scaled = sws_scale(swsContext, src->data, src->linesize, 0,
                               src->height, yuvFrame->data, yuvFrame->linesize);

        if (scaled != yuvFrame->height)
          throw std::runtime_error("Image scaling failed");
        yuvFrame->pts = static_cast<int64_t>(i);
        writePackets(codecContext, formatContext, stream, yuvFrame);
        std::cout << "Encoded " << (i + 1) << "/" << images.size() << "\r"
                  << std::flush;

      } catch (...) {
        av_frame_free(&src);
        throw;
      }
      av_frame_free(&src);
    }
    std::cout << std::endl;

    writePackets(codecContext, formatContext, stream, nullptr);
    check(av_write_trailer(formatContext), "Finalize MP4 file");

  } catch (...) {
    sws_freeContext(swsContext);
    av_frame_free(&yuvFrame);
    avcodec_free_context(&codecContext);
    if (formatContext) {
      if (isOpened)
        avio_closep(&formatContext->pb);
      avformat_free_context(formatContext);
    }
    throw;
  }
  sws_freeContext(swsContext);
  av_frame_free(&yuvFrame);
  avcodec_free_context(&codecContext);
  if (formatContext)
    avio_closep(&formatContext->pb);
  avformat_free_context(formatContext);
}

images_t getImages(const std::string &folder) {
  images_t images;
  for (const auto &entry : fs::directory_iterator(folder)) {
    if (!entry.is_regular_file()) {
      continue;
    }
    std::string ext = entry.path().extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    if (ext == ".jpg" || ext == ".jpeg" || ext == ".png" || ext == ".bmp") {
      images.push_back(entry.path().string());
    }
  }

  std::ranges::sort(images);

  return images;
}

std::string serializeSVG(xmlDocPtr doc) {
  xmlChar *buffer = nullptr;
  int size = 0;

  xmlDocDumpMemory(doc, &buffer, &size);

  if (!buffer)
    throw std::runtime_error("SVG serialization failed");

  std::string svg(reinterpret_cast<const char *>(buffer), size);

  xmlFree(buffer);
  return svg;
}

void drawSVG(cairo_t *cr, const std::string &svg, double opacity = 1.0) {
  GError *error = nullptr;

  RsvgHandle *handle = rsvg_handle_new_from_data(
      reinterpret_cast<const guint8 *>(svg.data()), svg.size(), &error);

  if (!handle) {
    std::string msg = error ? error->message : "Invalid SVG";
    if (error)
      g_error_free(error);
    throw std::runtime_error(msg);
  }

  RsvgRectangle viewport = {0, 0, static_cast<double>(width),
                            static_cast<double>(height)};
  cairo_push_group(cr);
  gboolean success = rsvg_handle_render_document(handle, cr, &viewport, &error);
  cairo_pop_group_to_source(cr);

  if (success)
    cairo_paint_with_alpha(cr, opacity);

  if (!success) {
    std::string msg = error ? error->message : "Render failed";
    if (error)
      g_error_free(error);
    g_object_unref(handle);
    throw std::runtime_error(msg);
  }
  g_object_unref(handle);
}

bool isDrawable(const std::string &name) {
  return name == "path" || name == "circle" || name == "ellipse" ||
         name == "rect" || name == "line" || name == "polyline" ||
         name == "polygon";
}

std::string getProperty(xmlNodePtr node, const char *name) {
  xmlChar *value = xmlGetProp(node, BAD_CAST name);

  if (!value)
    return "";

  std::string result(reinterpret_cast<const char *>(value));

  xmlFree(value);
  return result;
}

void setProperty(xmlNodePtr node, const char *name, const std::string &value) {
  xmlSetProp(node, BAD_CAST name, BAD_CAST value.c_str());
}

void animateNodes(xmlNodePtr node, double progress, double dashLength) {
  for (; node; node = node->next) {
    if (node->type != XML_ELEMENT_NODE)
      continue;

    std::string name(reinterpret_cast<const char *>(node->name));

    if (name == "defs" || name == "clipPath" || name == "mask" ||
        name == "symbol")
      continue;

    if (isDrawable(name)) {
      std::string stroke = getProperty(node, "stroke");

      std::string fill = getProperty(node, "fill");
      
      if(fill.empty()) {
        std::string style = getProperty(node, "style");
        std::stringstream ss(style);
        std::string token;
        while(std::getline(ss, token, ';')) {
          auto pos = token.find(':');
          if(pos == std::string::npos) continue;
          std::string key = token.substr(0, pos);

          if(key == "fill") {
            fill = token.substr(pos+1);
          }
        }
      }

      // std::cout << fill << std::endl;
      // int b = 0;
      // std::cin >> b;

      if (stroke.empty() || stroke == "node") {
        stroke = fill;

        if (stroke.empty() || stroke == "node") {
          stroke = "#ffffff";
        }
      }

      double offset = dashLength * (1.0 - progress);

      // std::string style = getProperty(node, "style");

      // xmlUnsetProp(node, BAD_CAST "style");
      // style += ";fill:none!important;";
      // style += "stroke:" + stroke + "!important;";
      // style += "stroke-width:2!important;";
      // style += "stroke-linecap:round!important;";
      // style += "stroke-linejoin:round!important;";
      //
      // style += "stroke-dasharray:" + std::to_string(dashLength) + " " +
      //          std::to_string(dashLength) + "!important;";
      //
      // style += "stroke-dashoffset:" + std::to_string(offset) + "!important;";
      //
      // setProperty(node, "style", style);

      xmlUnsetProp(node, BAD_CAST "style");

      setProperty(node, "stroke", stroke);
      setProperty(node, "fill", "none");
      // setProperty(node, "stroke-width", "2");
      setProperty(node, "stroke-dasharray",
                  std::to_string(dashLength) + " " +
                      std::to_string(dashLength));
      setProperty(node, "stroke-dashoffset", std::to_string(offset));

    } else if (name == "text" || name == "image" || name == "use") {
      setProperty(node, "display", "none");
    }
    animateNodes(node->children, progress, dashLength);
  }
}

std::string createOutlineSVG(xmlDocPtr original, double progress,
                             double dashLength) {
  xmlDocPtr copy = xmlCopyDoc(original, 1);

  if (!copy)
    throw std::runtime_error("SVG copy failed");

  animateNodes(xmlDocGetRootElement(copy), progress, dashLength);

  std::string svg = serializeSVG(copy);
  xmlFreeDoc(copy);
  // int a = 0;
  // std::cout << svg << std::endl;
  // std::cin >> a;
  return svg;
}

void renderFrame(xmlDocPtr doc, const std::string &originalSVG, double progress,
                 double dashLength, const std::string &filename) {
  // cairo_surface_t *surface =
  //     cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
  // cairo_t *cr = cairo_create(surface);
  // cairo_set_source_rgb(cr, 0.05, 0.05, 0.05);
  // cairo_paint(cr);

  Canvas canvas{width, height, {0.05, 0.05, 0.05}};
  
  try {
    SvgDocument originalSVGDoc{originalSVG};
    if (progress >= 1.0) {
      // drawSVG(cr, originalSVG);
      canvas.draw(originalSVGDoc);
    } else if (progress > 0.0) {
      if (progress <= 0.8) {
        double t = smooth(progress / 0.8);

        // std::string outline = createOutlineSVG(doc, t, dashLength);
        SvgDocument outlineDoc{createOutlineSVG(doc, t, dashLength)};

        // drawSVG(cr, outline);
        canvas.draw(outlineDoc);
      } else {
        double t = smooth((progress - 0.8) / 0.2);

        // std::string outline = createOutlineSVG(doc, 1.0, dashLength);
        SvgDocument outlineDoc{createOutlineSVG(doc, 1.0, dashLength)};

        // drawSVG(cr, outline, 1.0 - t);
        canvas.draw(outlineDoc, 1.0 - t);
        // drawSVG(cr, originalSVG, t);
        canvas.draw(originalSVGDoc, t);
      }
    }

    canvas.WriteToPng(filename);

    // cairo_status_t status =
    //     cairo_surface_write_to_png(surface, filename.c_str());
    
    // if (status != CAIRO_STATUS_SUCCESS)
    //   throw std::runtime_error(cairo_status_to_string(status));
  } catch (...) {
    // cairo_destroy(cr);
    // cairo_surface_destroy(surface);
    throw;
  }

  // cairo_destroy(cr);
  // cairo_surface_destroy(surface);
}

void animateSVG(const std::string &input, const std::string &outputFolder,
                double dashLength = 2000.0) {
  xmlDocPtr doc = xmlReadFile(input.c_str(), nullptr, XML_PARSE_NONET);

  if (!doc)
    throw std::runtime_error("Cannot open SVG");

  try {
    fs::create_directories(outputFolder);

    std::string originalSVG = serializeSVG(doc);
    for (int i = 0; i < total_frames; ++i) {
      double progress = static_cast<double>(i) / (total_frames - 1);
      char filename[256];

      std::snprintf(filename, sizeof(filename), "frames/frames%05d.png", i);

      renderFrame(doc, originalSVG, progress, dashLength, filename);

      std::cout << "\rRendered " << i + 1 << "/" << total_frames << std::flush;
    }
  } catch (...) {
    xmlFreeDoc(doc);
    throw;
  }
  xmlFreeDoc(doc);
  std::cout << "\nAnimation complete!" << std::endl;
}

int main() {
  fs::create_directories("frames");

  animateSVG("img1.svg", "frames", 10000.0);

  imagesToVideo(getImages("frames"), "output.mp4", width, height, fps);
  return 0;
}
