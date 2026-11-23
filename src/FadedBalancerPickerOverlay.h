// OFX 1.5 drawing suite and legacy OpenGL overlays use the same panel
// coordinates.
#include "ofxsSupportPrivate.h"
#ifdef FB_PICKER_GL
#ifdef __APPLE__
#include <OpenGL/gl.h>
#else
#include <GL/gl.h>
#endif
#endif

namespace fbmatch {
class PickerOverlay : public OFX::OverlayInteract {
  FadedBalancerUnified &fx;
  // Drag state: a click samples a point; a drag draws a sampling box.
  int dragging = -1;  // 0 source panel, 1 reference panel
  OfxPointD dragStart{0, 0};

  static const char *pointId(int side) {
    return side == 0 ? "matchSourcePoint" : "matchReferencePoint";
  }
  static const char *areaId(int side) {
    return side == 0 ? "matchSourceArea" : "matchReferenceArea";
  }

public:
  PickerOverlay(OfxInteractHandle handle, OFX::ImageEffect *effect)
      : OFX::OverlayInteract(handle),
        fx(*static_cast<FadedBalancerUnified *>(effect)) {
    addParamToSlaveTo(fx.fetchDouble2DParam("matchSourcePoint"));
    addParamToSlaveTo(fx.fetchDouble2DParam("matchReferencePoint"));
    addParamToSlaveTo(fx.fetchDouble2DParam("matchSourceArea"));
    addParamToSlaveTo(fx.fetchDouble2DParam("matchReferenceArea"));
  }

  bool draw(const OFX::DrawArgs &args) override {
    auto images = fx.pickerImages();
    if (!images || images->time != args.time)
      return false;
    auto *suite = args.context ? OFX::Private::gDrawSuite : nullptr;
    if (!suite) {
#ifdef FB_PICKER_GL
      if (!glGetString(GL_VERSION))
        return false;
      glPushAttrib(GL_CURRENT_BIT | GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT |
                   GL_POLYGON_BIT);
      glDisable(GL_TEXTURE_2D);
      glDisable(GL_LIGHTING);
      glDisable(GL_DEPTH_TEST);
      glDisable(GL_BLEND);
      glDisable(GL_CULL_FACE);
      glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
      glBegin(GL_QUADS);
#else
      return false;
#endif
    }
    auto rect = [&](double x, double y, double right, double top,
                    const RGB &rgb) {
      if (suite) {
        OfxRGBAColourF c = {rgb[0], rgb[1], rgb[2], 1.f};
        OfxPointD corners[2] = {{x, y}, {right, top}};
        suite->setColour(args.context, &c);
        suite->draw(args.context, kOfxDrawPrimitiveRectangle, corners, 2);
      }
#ifdef FB_PICKER_GL
      else {
        glColor3fv(rgb.data());
        glVertex2d(x, y);
        glVertex2d(right, y);
        glVertex2d(right, top);
        glVertex2d(x, top);
      }
#endif
    };

    const auto &back = images->bounds;
    rect(back.x1, back.y1, back.x2, back.y2, RGB{.035f, .035f, .035f});
    for (auto image : {&images->source, &images->target}) {
      auto bounds = image->panel;
      double dx = (bounds.x2 - bounds.x1) / image->width,
             dy = (bounds.y2 - bounds.y1) / image->height;
      for (int j = 0; j < image->height; ++j)
        for (int i = 0; i < image->width; ++i) {
          double x = bounds.x1 + i * dx, y = bounds.y1 + j * dy;
          rect(x, y, x + dx, y + dy, image->pixels[j * image->width + i]);
        }
      double u, v;
      fx.fetchDouble2DParam(image == &images->source ? "matchSourcePoint"
                                                     : "matchReferencePoint")
          ->getValue(u, v);
      double x = bounds.x1 + u * (bounds.x2 - bounds.x1),
             y = bounds.y1 + v * (bounds.y2 - bounds.y1);
      double aw, ah;
      fx.fetchDouble2DParam(image == &images->source ? "matchSourceArea"
                                                     : "matchReferenceArea")
          ->getValue(aw, ah);
      if (aw > 0 && ah > 0) {
        // Sampling box outline: dark under light so it reads on any picture.
        const double hw = .5 * aw * (bounds.x2 - bounds.x1),
                     hh = .5 * ah * (bounds.y2 - bounds.y1);
        for (int k = 2; k >= 1; --k) {
          RGB colour = k == 2 ? RGB{0, 0, 0} : RGB{1, 1, 1};
          const double px = k * args.pixelScale.x, py = k * args.pixelScale.y;
          rect(x - hw - px, y - hh - py, x + hw + px, y - hh + py, colour);
          rect(x - hw - px, y + hh - py, x + hw + px, y + hh + py, colour);
          rect(x - hw - px, y - hh - py, x - hw + px, y + hh + py, colour);
          rect(x + hw - px, y - hh - py, x + hw + px, y + hh + py, colour);
        }
      }
      for (int k = 2; k >= 1; --k) {
        RGB colour = k == 2 ? RGB{0, 0, 0} : RGB{1, 1, 1};
        rect(x - 6 * args.pixelScale.x, y - k * args.pixelScale.y,
             x + 6 * args.pixelScale.x, y + k * args.pixelScale.y, colour);
        rect(x - k * args.pixelScale.x, y - 6 * args.pixelScale.y,
             x + k * args.pixelScale.x, y + 6 * args.pixelScale.y, colour);
      }
    }
#ifdef FB_PICKER_GL
    if (!suite) {
      glEnd();
      glPopAttrib();
    }
#endif
    return true;
  }

  bool penDown(const OFX::PenArgs &args) override {
    auto images = fx.pickerImages();
    if (!images || images->time != args.time)
      return false;
    OfxPointD uv;
    for (auto image : {&images->source, &images->target}) {
      if (!locate(image->panel, args.penPosition, uv))
        continue;
      dragging = image == &images->source ? 0 : 1;
      dragStart = uv;
      fx.fetchDouble2DParam(pointId(dragging))->setValue(uv.x, uv.y);
      fx.fetchDouble2DParam(areaId(dragging))->setValue(0, 0);
      requestRedraw();
      return true;
    }
    return false;
  }

  bool penMotion(const OFX::PenArgs &args) override {
    if (dragging < 0)
      return false;
    auto images = fx.pickerImages();
    if (!images || images->time != args.time) {
      dragging = -1;
      return false;
    }
    const auto &panel = dragging == 0 ? images->source.panel
                                      : images->target.panel;
    const double u = std::clamp((args.penPosition.x - panel.x1) /
                                    (panel.x2 - panel.x1), 0., 1.),
                 v = std::clamp((args.penPosition.y - panel.y1) /
                                    (panel.y2 - panel.y1), 0., 1.);
    fx.fetchDouble2DParam(pointId(dragging))
        ->setValue(.5 * (u + dragStart.x), .5 * (v + dragStart.y));
    fx.fetchDouble2DParam(areaId(dragging))
        ->setValue(std::abs(u - dragStart.x), std::abs(v - dragStart.y));
    requestRedraw();
    return true;
  }

  bool penUp(const OFX::PenArgs &args) override {
    if (dragging < 0)
      return false;
    penMotion(args);
    dragging = -1;
    return true;
  }
};
struct PickerDescriptor
    : public OFX::DefaultEffectOverlayDescriptor<PickerDescriptor,
                                                 PickerOverlay> {};
} // namespace fbmatch
