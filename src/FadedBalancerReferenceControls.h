// Included after the host pixel reader and preset representation.
namespace fbmatch {
struct PatchControls {
  OFX::ChoiceParam *mode;
  OFX::RGBParam *from, *to;
  OFX::DoubleParam *width, *strength, *tone;
  OFX::ChoiceParam *preset;
};

inline RGB colour(OFX::RGBParam *p, double time) {
  double r, g, b;
  p->getValueAtTime(time, r, g, b);
  return {float(r), float(g), float(b)};
}

class Controls {
  OFX::ImageEffect &effect;
  std::shared_ptr<const Picker> picker;
  std::array<PatchControls, 4> patches;
  OFX::DoubleParam *mix, *amount;
  OFX::BooleanParam *enabled, *coverage;
  OFX::Double2DParam *scale, *offset;
  OFX::BooleanParam *keepOthers;
  OFX::IntParam *keepCount;
  std::array<OFX::RGBParam *, 8> keep;
  std::function<fbdensity::UnfadeSettings(double)> density;

  fbdensity::UnfadeSettings densityAt(double time) const {
    return density ? density(time) : fbdensity::UnfadeSettings{};
  }

public:
  // The Auto Balance settings at a given time; patch keys are taken from the
  // Auto Balance colour so they track the kernel exactly.
  void setDensitySource(std::function<fbdensity::UnfadeSettings(double)> f) {
    density = std::move(f);
  }
  OFX::Clip *reference;
  explicit Controls(OFX::ImageEffect &fx) : effect(fx) {
    reference = fx.getContext() == OFX::eContextGeneral
                    ? fx.fetchClip("Reference")
                    : nullptr;
    mix = fx.fetchDoubleParam("referenceMix");
    amount = fx.fetchDoubleParam("frameMatchStrength");
    enabled = fx.fetchBooleanParam("frameMatchEnabled");
    coverage = fx.fetchBooleanParam("matchCoverage");
    scale = fx.fetchDouble2DParam("frameMatchScale");
    offset = fx.fetchDouble2DParam("frameMatchOffset");
    for (size_t i = 0; i < patches.size(); ++i) {
      std::string id = "matchPatch" + std::to_string(i + 1);
      patches[i] = {
          fx.fetchChoiceParam(id + "Mode"), fx.fetchRGBParam(id + "Source"),
          fx.fetchRGBParam(id + "Target"), fx.fetchDoubleParam(id + "Range"),
          fx.fetchDoubleParam(id + "Strength"),
          fx.fetchDoubleParam(id + "ToneRange"),
          fx.fetchChoiceParam(id + "TargetPreset")};
    }
    keepOthers = fx.fetchBooleanParam("matchKeepOthers");
    keepCount = fx.fetchIntParam("matchKeepCount");
    for (size_t i = 0; i < keep.size(); ++i)
      keep[i] = fx.fetchRGBParam("matchKeep" + std::to_string(i + 1));
  }

  // A built-in target fills the Target swatch (in the reference encoding)
  // and the material's usual colour range.
  void applyTargetPreset(const std::string &patchId) {
    for (size_t i = 0; i < patches.size(); ++i) {
      if ("matchPatch" + std::to_string(i + 1) != patchId) continue;
      auto &p = patches[i];
      int choice = 0;
      p.preset->getValue(choice);
      if (choice <= 0) return;
      int encoding = 0;
      effect.fetchChoiceParam("referenceEncoding")->getValue(encoding);
      const RGB t = memoryColour(choice - 1, encoding == 1);
      effect.beginEditBlock("Built-in target");
      p.to->setValue(t[0], t[1], t[2]);
      p.width->setValue(memoryColours()[size_t(choice - 1)].range);
      effect.endEditBlock();
    }
  }
  void refreshTargetPresets() {
    for (size_t i = 0; i < patches.size(); ++i) {
      int choice = 0;
      patches[i].preset->getValue(choice);
      if (choice <= 0) continue;
      int encoding = 0;
      effect.fetchChoiceParam("referenceEncoding")->getValue(encoding);
      const RGB t = memoryColour(choice - 1, encoding == 1);
      patches[i].to->setValue(t[0], t[1], t[2]);
    }
  }

  ReferenceMatch settings(double time) const {
    ReferenceMatch out{};
    out.mix = float(mix->getValueAtTime(time));
    out.coverage = coverage->getValueAtTime(time);
    if (out.mix == 0 && !out.coverage)
      return out;
    if (enabled->getValueAtTime(time)) {
      double x, y;
      scale->getValueAtTime(time, x, y);
      out.scaleRed = float(x);
      out.scaleBlue = float(y);
      offset->getValueAtTime(time, x, y);
      out.offsetRed = float(x);
      out.offsetBlue = float(y);
      out.palette = float(amount->getValueAtTime(time));
    }
    const auto dens = densityAt(time);
    float widthSum = 0;
    int widthCount = 0;
    for (const auto &p : patches) {
      int mode = 0;
      p.mode->getValueAtTime(time, mode);
      if (!mode)
        continue;
      Key from = matchKey(colour(p.from, time), dens);
      Key to = targetKey(colour(p.to, time));
      float width = std::max(.005f, float(p.width->getValueAtTime(time)));
      float tone = std::max(.05f, float(p.tone->getValueAtTime(time)));
      out.patches[out.count++] = {from.red,
                                  from.blue,
                                  from.luma,
                                  to.red - from.red,
                                  to.blue - from.blue,
                                  .5f / (width * width),
                                  .5f / (tone * tone),
                                  float(p.strength->getValueAtTime(time)),
                                  mode == 2};
      if (mode == 1) {
        widthSum += width;
        widthCount++;
      }
    }
    // Keep anchors: scene colours nobody picked hold their Auto Balance
    // colour, so each match stays on its own material. Anchors that sit on a
    // matched patch are dropped so they cannot cancel it.
    const float keepWidth = widthCount ? widthSum / widthCount : .12f;
    out.keepInvTwoVariance = .5f / (keepWidth * keepWidth);
    if (widthCount && keepOthers->getValueAtTime(time)) {
      const int n = std::clamp(keepCount->getValueAtTime(time), 0, 8);
      for (int i = 0; i < n; ++i) {
        Key k = matchKey(colour(keep[i], time), dens);
        bool nearPatch = false;
        for (int j = 0; j < out.count; ++j) {
          const auto &pt = out.patches[j];
          if (pt.protect) continue;
          // Only discard anchors inside the sampled colour's core. A broad
          // exclusion also drops nearby materials that the anchor could hold.
          const float dr = (k.red - pt.red) / keepWidth;
          const float db = (k.blue - pt.blue) / keepWidth;
          const float dy = (k.luma - pt.luma) / .35f;
          if (dr * dr + db * db + dy * dy < 1.0f)
            nearPatch = true;
        }
        if (!nearPatch && std::isfinite(k.red) && std::isfinite(k.blue))
          out.keep[out.keepCount++] = {k.red, k.blue, k.luma};
      }
    }
    return out;
  }

  void preset(TemplateData &data, double time, bool load) {
    auto scalar = [&](const std::string &id, OFX::DoubleParam *p,
                      double fallback) {
      if (load)
        p->setValue(data.doubleParams.count(id) ? data.doubleParams.at(id)
                                                : fallback);
      else
        data.doubleParams[id] = p->getValueAtTime(time);
    };
    auto flag = [&](const std::string &id, OFX::BooleanParam *p) {
      if (load)
        p->setValue(data.boolParams.count(id) && data.boolParams.at(id));
      else
        data.boolParams[id] = p->getValueAtTime(time);
    };
    auto pair = [&](const std::string &id, OFX::Double2DParam *p,
                    double fallback) {
      if (load) {
        auto get = [&](const std::string &key) {
          return data.doubleParams.count(key) ? data.doubleParams.at(key)
                                              : fallback;
        };
        p->setValue(get(id + "R"), get(id + "B"));
      } else
        p->getValueAtTime(time, data.doubleParams[id + "R"],
                          data.doubleParams[id + "B"]);
    };
    scalar("referenceMix", mix, 1);
    scalar("frameMatchStrength", amount, .35);
    flag("frameMatchEnabled", enabled);
    flag("matchCoverage", coverage);
    pair("frameMatchScale", scale, 1);
    pair("frameMatchOffset", offset, 0);
    flag("matchKeepOthers", keepOthers);
    if (load) {
      if (!data.boolParams.count("matchKeepOthers"))
        keepOthers->setValue(true);
      keepCount->setValue(data.intParams.count("matchKeepCount")
                              ? data.intParams.at("matchKeepCount")
                              : 0);
    } else {
      keepCount->getValueAtTime(time, data.intParams["matchKeepCount"]);
    }
    for (size_t i = 0; i < keep.size(); ++i) {
      std::string k = "matchKeep" + std::to_string(i + 1);
      auto get = [&](const char *c) {
        return data.doubleParams.count(k + c) ? data.doubleParams.at(k + c)
                                              : .5;
      };
      if (load)
        keep[i]->setValue(get("R"), get("G"), get("B"));
      else
        keep[i]->getValueAtTime(time, data.doubleParams[k + "R"],
                                data.doubleParams[k + "G"],
                                data.doubleParams[k + "B"]);
    }
    for (size_t i = 0; i < patches.size(); ++i) {
      auto &p = patches[i];
      std::string id = "matchPatch" + std::to_string(i + 1);
      if (load)
        p.mode->setValue(data.intParams.count(id + "Mode")
                             ? data.intParams.at(id + "Mode")
                             : 0);
      else
        p.mode->getValueAtTime(time, data.intParams[id + "Mode"]);
      scalar(id + "Range", p.width, .12);
      scalar(id + "Strength", p.strength, 1);
      scalar(id + "ToneRange", p.tone, .7);
      if (load)
        p.preset->setValue(data.intParams.count(id + "TargetPreset")
                               ? data.intParams.at(id + "TargetPreset")
                               : 0);
      else
        p.preset->getValueAtTime(time, data.intParams[id + "TargetPreset"]);
      for (auto item :
           {std::make_pair("Source", p.from), std::make_pair("Target", p.to)}) {
        std::string k = id + item.first;
        auto get = [&](const char *c) {
          return data.doubleParams.count(k + c) ? data.doubleParams.at(k + c)
                                                : .5;
        };
        if (load)
          item.second->setValue(get("R"), get("G"), get("B"));
        else
          item.second->getValueAtTime(time, data.doubleParams[k + "R"],
                                      data.doubleParams[k + "G"],
                                      data.doubleParams[k + "B"]);
      }
    }
  }

  void exportCube(double time) {
    auto *status = effect.fetchStringParam("referenceStatus");
    try {
      std::string path;
      effect.fetchStringParam("referenceCubePath")->getValueAtTime(time, path);
      auto match = settings(time);
      match.coverage = 0;
      saveCube(path, match, densityAt(time));
      status->setValue("Exported reference LUT.");
    } catch (const std::exception &e) {
      status->setValue(e.what());
    }
  }

  std::shared_ptr<const Picker> images() const {
    return std::atomic_load(&picker);
  }
  void closePicker() {
    if (images()) {
      std::atomic_store(&picker, std::shared_ptr<const Picker>{});
      effect.redrawOverlays();
    }
  }

  void capture(OFX::Clip *source, double time, bool whole,
               bool showPicker = false) {
    auto *status = effect.fetchStringParam("referenceStatus");
    try {
      std::unique_ptr<OFX::Image> src(source->fetchImage(time)), ref;
      std::unique_ptr<Still> still;
      std::string path;
      effect.fetchStringParam("referenceFile")->getValueAtTime(time, path);
      if (!path.empty())
        still = std::make_unique<Still>(path);
      else if (reference && reference->isConnected())
        ref.reset(reference->fetchImage(time));
      if (!src)
        throw std::runtime_error("The source frame is unavailable.");
      // A built-in target on the selected slot needs no reference picture:
      // the reference side becomes a flat swatch of that colour.
      int slotChoice = 0, slotPreset = 0;
      effect.fetchChoiceParam("matchSlot")->getValue(slotChoice);
      patches.at(size_t(slotChoice)).preset->getValue(slotPreset);
      const bool builtIn = !whole && slotPreset > 0;
      int targetEncoding = 0;
      effect.fetchChoiceParam("referenceEncoding")->getValue(targetEncoding);
      const RGB builtInColour = builtIn ? memoryColour(slotPreset - 1, targetEncoding == 1)
                                        : RGB{0, 0, 0};
      if (!still && !ref && !builtIn)
        throw std::runtime_error(
            "Choose a reference still, connect the Reference input, or pick a "
            "built-in Target for this patch.");
      const auto readHost = [](OFX::Image &img, int x, int y, RGB &v) {
        const auto bounds = img.getBounds();
        float rgba[4];
        if (!readHostPixelAsFloat(
                img.getPixelAddress(bounds.x1 + x, bounds.y1 + y),
                img.getPixelDepth(), img.getPixelComponents(), rgba) ||
            !(rgba[3] > .01f))
          return false;
        v = {rgba[0], rgba[1], rgba[2]};
        return std::isfinite(v[0]) && std::isfinite(v[1]) &&
               std::isfinite(v[2]);
      };
      int encoding = 0;
      effect.fetchChoiceParam("referenceEncoding")->getValue(encoding);
      auto readSource = [&](int x, int y, RGB &v) {
        return readHost(*src, x, y, v);
      };
      auto readReference = [&](int x, int y, RGB &v) {
        if (builtIn) {
          v = builtInColour;
          return true;
        }
        return still ? still->read(x, y, encoding == 1, v)
                     : readHost(*ref, x, y, v);
      };
      auto s = src->getBounds(),
           r = builtIn ? OfxRectI{0, 0, 64, 64}
               : ref   ? ref->getBounds()
                       : OfxRectI{0, 0, still->width, still->height};
      int sw = s.x2 - s.x1, sh = s.y2 - s.y1, rw = r.x2 - r.x1,
          rh = r.y2 - r.y1;
      if (std::min({sw, sh, rw, rh}) < 1)
        throw std::runtime_error("A sampled frame is empty.");
      if (showPicker) {
        auto rod = source->getRegionOfDefinition(time);
        double mid = .5 * (rod.x1 + rod.x2);
        OfxRectD left = {rod.x1, rod.y1, mid, rod.y2},
                 right = {mid, rod.y1, rod.x2, rod.y2};
        const double gutter = (rod.x2 - rod.x1) * .004;
        left.x2 -= gutter;
        right.x1 += gutter;
        auto images = std::make_shared<Picker>();
        images->time = time;
        images->bounds = rod;
        const auto dens = densityAt(time);
        auto previewSource = [&](int x, int y, RGB &v) {
          if (!readSource(x, y, v)) return false;
          fbdensity::applyBalance(dens, v[0], v[1], v[2]);
          return true;
        };
        images->source =
            thumbnail(sw, sh, source->getPixelAspectRatio(), left, previewSource);
        auto previewRef = [&](int x, int y, RGB &v) {
          return still && !builtIn ? still->read(x, y, false, v)
                                   : readReference(x, y, v);
        };
        images->target =
            thumbnail(rw, rh, ref && !builtIn ? reference->getPixelAspectRatio() : 1.,
                      right, previewRef);
        std::atomic_store(&picker, std::shared_ptr<const Picker>(images));
        effect.redrawOverlays();
        status->setValue("Pick a colour on the Auto Balance preview and its "
                         "target on the right, then save the pair.");
        return;
      }
      if (whole) {
        auto a = samplePalette(sw, sh, readSource),
             b = samplePalette(rw, rh, readReference);
        float gains[2], shifts[2];
        for (int k = 0; k < 2; ++k) {
          gains[k] = a.span[k] > .015f
                         ? std::clamp(b.span[k] / a.span[k], .67f, 1.5f)
                         : 1.f;
          shifts[k] = std::clamp(b.median[k] - a.median[k], -.08f, .08f) +
                      (1 - gains[k]) * a.median[k];
        }
        effect.beginEditBlock("Match whole frame");
        scale->setValue(gains[0], gains[1]);
        offset->setValue(shifts[0], shifts[1]);
        enabled->setValue(true);
        effect.endEditBlock();
        status->setValue("Whole-frame match saved.");
      } else {
        double x, y, aw, ah;
        const auto dens = densityAt(time);
        effect.fetchDouble2DParam("matchSourcePoint")->getValue(x, y);
        effect.fetchDouble2DParam("matchSourceArea")->getValue(aw, ah);
        AreaSample sa = sampleArea(sw, sh, x, y, aw, ah, readSource, &dens);
        effect.fetchDouble2DParam("matchReferencePoint")->getValue(x, y);
        effect.fetchDouble2DParam("matchReferenceArea")->getValue(aw, ah);
        AreaSample sb =
            sampleArea(rw, rh, x, y, aw, ah, readReference,
                       static_cast<const fbdensity::UnfadeSettings *>(nullptr));
        RGB a = sa.median, b = sb.median;
        int slot = 0;
        effect.fetchChoiceParam("matchSlot")->getValue(slot);
        auto &p = patches.at(slot);
        // Representative scene colours for the keep anchors, from the same
        // source frame the patch was sampled on.
        auto keepColours =
            sampleKeepColours(sw, sh, readSource, densityAt(time));
        const bool sampledKeep = !keepColours.empty();
        if (sa.area) {
          // The box says which colours belong to the material: a keep colour
          // inside the box's own colour and tone range would hold back the
          // very skin (or fabric) that was selected, so it is dropped.
          const Key centre = matchKey(a, dens);
          keepColours.erase(
              std::remove_if(keepColours.begin(), keepColours.end(),
                             [&](const RGB &c) {
                               const Key k = matchKey(c, dens);
                               const float dr = (k.red - centre.red) / sa.range,
                                           db = (k.blue - centre.blue) / sa.range,
                                           dy = (k.luma - centre.luma) / sa.toneRange;
                               return dr * dr + db * db + dy * dy < 1.5f * 1.5f;
                             }),
              keepColours.end());
        }
        // Reach check for a box pick: how strongly the patch also acts on the
        // rest of the frame. This is reported, not corrected: the same
        // material often continues outside the box, so only the user can say
        // whether that reach is wanted or is spill.
        SpillEstimate spill;
        if (sa.area) {
          double px, py, boxW, boxH;
          effect.fetchDouble2DParam("matchSourcePoint")->getValue(px, py);
          effect.fetchDouble2DParam("matchSourceArea")->getValue(boxW, boxH);
          spill = estimateSpill(sw, sh, readSource, dens, matchKey(a, dens),
                                sa.range, sa.toneRange, keepColours, px, py,
                                boxW, boxH);
        }
        effect.beginEditBlock("Sample patch pair");
        p.from->setValue(a[0], a[1], a[2]);
        p.to->setValue(b[0], b[1], b[2]);
        p.mode->setValue(1);
        if (sa.area) {
          // The selected area defines which colours belong to the material.
          p.width->setValue(sa.range);
          p.tone->setValue(sa.toneRange);
        } else if (builtIn) {
          p.width->setValue(memoryColours()[size_t(slotPreset - 1)].range);
        }
        if (sampledKeep) {
          for (size_t i = 0; i < keepColours.size() && i < keep.size(); ++i)
            keep[i]->setValue(keepColours[i][0], keepColours[i][1],
                              keepColours[i][2]);
          keepCount->setValue(int(std::min(keepColours.size(), keep.size())));
        }
        effect.endEditBlock();
        std::string what = "Saved colour pair in patch " + std::to_string(slot + 1);
        if (builtIn && !memoryColours()[size_t(slotPreset - 1)].skin)
          what += " (non-skin target: results depend on how well Auto Balance "
                  "separated this material)";
        if (sa.area) {
          char detail[96];
          std::snprintf(detail, sizeof detail,
                        " from %d source pixels (colour range %.3f, tone range %.2f)",
                        sa.count, sa.range, sa.toneRange);
          what += detail;
          char spillText[160];
          if (spill.outside > .5f)
            std::snprintf(spillText, sizeof spillText,
                          ". Also reaches about %d%% strength across the rest of "
                          "the frame: this colour may not be separable here. "
                          "Check Show affected colours; a host mask may be needed",
                          int(std::round(spill.outside * 100)));
          else
            std::snprintf(spillText, sizeof spillText,
                          "; about %d%% strength elsewhere in the frame",
                          int(std::round(spill.outside * 100)));
          what += spillText;
        }
        status->setValue(what + ".");
      }
      closePicker();
    } catch (const std::exception &e) {
      closePicker();
      status->setValue(e.what());
    }
  }
};
} // namespace fbmatch
