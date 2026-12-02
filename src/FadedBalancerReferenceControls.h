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
  OFX::StringParam *hueCurve = nullptr;
  OFX::StringParam *shotMatch = nullptr;
  OFX::BooleanParam *keepOthers;
  OFX::IntParam *keepCount;
  std::array<OFX::RGBParam *, 8> keep;
  std::function<fbdensity::UnfadeSettings(double)> density;
  bool patchAutoDetected[4] = {false, false, false, false};
  int patchAutoFamily[4] = {-1, -1, -1, -1};
  mutable PluginMutex stillMutex;
  mutable std::string cachedStillPath;
  mutable std::shared_ptr<const Still> cachedStillImage;
  mutable std::string chosenStillPath;
  mutable std::string chosenCubePath;
  mutable PluginMutex liveMatchMutex;
  bool hasLiveMatch = false;
  ReferenceMatch liveMatch{};
  std::string liveMatchEncoded;
  std::string liveMatchBaseText;

  fbdensity::UnfadeSettings densityAt(double time) const {
    return density ? density(time) : fbdensity::UnfadeSettings{};
  }

  static bool isDefaultSwatch(const RGB &c) {
    return std::abs(c[0] - .5f) < 1e-4f && std::abs(c[1] - .5f) < 1e-4f &&
           std::abs(c[2] - .5f) < 1e-4f;
  }

  static bool readHostPixel(OFX::Image &img, int x, int y, RGB &v) {
    const auto bounds = img.getBounds();
    float rgba[4];
    if (!readHostPixelAsFloat(
            img.getPixelAddress(bounds.x1 + x, bounds.y1 + y),
            img.getPixelDepth(), img.getPixelComponents(), rgba) ||
        !(rgba[3] > .01f))
      return false;
    v = {rgba[0], rgba[1], rgba[2]};
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
  }

  std::shared_ptr<const Still> loadStillCached(const std::string &path) const {
    if (path.empty()) return {};
    std::lock_guard<PluginMutex> lock(stillMutex);
    if (cachedStillImage && cachedStillPath == path) return cachedStillImage;
    auto loaded = std::make_shared<Still>(path);
    cachedStillPath = path;
    cachedStillImage = loaded;
    return loaded;
  }

  void sampleAutoKeepColours(OFX::Clip *source, double time,
                             const Key *excludeKey, float excludeRange,
                             float excludeTone) {
    if (!source) return;
    try {
      std::unique_ptr<OFX::Image> src(source->fetchImage(time));
      if (!src) return;
      const auto s = src->getBounds();
      const int sw = s.x2 - s.x1, sh = s.y2 - s.y1;
      if (sw < 1 || sh < 1) return;
      const auto dens = densityAt(time);
      auto readSource = [&](int x, int y, RGB &v) {
        return readHostPixel(*src, x, y, v);
      };
      auto keepColours = sampleKeepColours(sw, sh, readSource, dens);
      if (keepColours.empty()) return;
      if (excludeKey) {
        const float r = std::max(.05f, excludeRange);
        const float tr = std::max(.35f, excludeTone);
        keepColours.erase(
            std::remove_if(keepColours.begin(), keepColours.end(),
                           [&](const RGB &c) {
                             const Key k = matchKey(c, dens);
                             const float dr = (k.red - excludeKey->red) / r,
                                         db = (k.blue - excludeKey->blue) / r,
                                         dy = (k.luma - excludeKey->luma) / tr;
                             return dr * dr + db * db + dy * dy < 1.5f * 1.5f;
                           }),
            keepColours.end());
      }
      for (size_t i = 0; i < keepColours.size() && i < keep.size(); ++i)
        keep[i]->setValue(keepColours[i][0], keepColours[i][1],
                          keepColours[i][2]);
      keepCount->setValue(int(std::min(keepColours.size(), keep.size())));
    } catch (...) {
    }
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
    hueCurve = fx.fetchStringParam("frameMatchHueCurve");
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

  void setShotMatch(OFX::StringParam *param) { shotMatch = param; }

  void setLiveMatch(const WholeFrameFit &fit, double time) {
    const std::string encoded = fbshot::encode(fit);
    ReferenceMatch parsed{};
    fbshot::readMatch(encoded, parsed);
    std::string base;
    if (shotMatch) shotMatch->getValueAtTime(time, base);
    std::lock_guard<PluginMutex> lock(liveMatchMutex);
    liveMatch = parsed;
    liveMatchEncoded = encoded;
    liveMatchBaseText = base;
    hasLiveMatch = true;
  }

  void clearLiveMatch() {
    std::lock_guard<PluginMutex> lock(liveMatchMutex);
    hasLiveMatch = false;
    liveMatchEncoded.clear();
    liveMatchBaseText.clear();
  }

  std::string copyableMatchText(double time) const {
    std::string saved;
    if (shotMatch) shotMatch->getValueAtTime(time, saved);
    {
      std::lock_guard<PluginMutex> lock(liveMatchMutex);
      if (hasLiveMatch && saved == liveMatchBaseText && !liveMatchEncoded.empty())
        return liveMatchEncoded;
    }
    return saved;
  }

  static PluginMutex &sharedDialogMutex() {
    static PluginMutex m;
    return m;
  }
  static std::string &sharedChosenStillPath() {
    static std::string s;
    return s;
  }
  static std::string &sharedChosenCubePath() {
    static std::string s;
    return s;
  }

  void invalidateStillCache() {
    std::lock_guard<PluginMutex> lock(stillMutex);
    cachedStillPath.clear();
    cachedStillImage.reset();
  }

  void setChosenStillPath(const std::string &path) {
    {
      std::lock_guard<PluginMutex> lock(stillMutex);
      chosenStillPath = path;
      cachedStillPath.clear();
      cachedStillImage.reset();
    }
    if (shotMatch) {
      std::lock_guard<PluginMutex> slock(sharedDialogMutex());
      sharedChosenStillPath() = path;
    }
  }

  void clearChosenStillPath() {
    {
      std::lock_guard<PluginMutex> lock(stillMutex);
      chosenStillPath.clear();
      cachedStillPath.clear();
      cachedStillImage.reset();
    }
    if (shotMatch) {
      std::lock_guard<PluginMutex> slock(sharedDialogMutex());
      sharedChosenStillPath().clear();
    }
  }

  std::string effectiveStillPath(double time) const {
    std::string path;
    effect.fetchStringParam("referenceFile")->getValueAtTime(time, path);
    if (!path.empty()) return path;
    {
      std::lock_guard<PluginMutex> lock(stillMutex);
      if (!chosenStillPath.empty()) return chosenStillPath;
    }
    if (shotMatch) {
      std::lock_guard<PluginMutex> slock(sharedDialogMutex());
      return sharedChosenStillPath();
    }
    return {};
  }

  void setChosenCubePath(const std::string &path) {
    {
      std::lock_guard<PluginMutex> lock(stillMutex);
      chosenCubePath = path;
    }
    if (shotMatch) {
      std::lock_guard<PluginMutex> slock(sharedDialogMutex());
      sharedChosenCubePath() = path;
    }
  }

  void clearChosenCubePath() {
    {
      std::lock_guard<PluginMutex> lock(stillMutex);
      chosenCubePath.clear();
    }
    if (shotMatch) {
      std::lock_guard<PluginMutex> slock(sharedDialogMutex());
      sharedChosenCubePath().clear();
    }
  }

  std::string effectiveCubePath(double time) const {
    std::string path;
    effect.fetchStringParam("referenceCubePath")->getValueAtTime(time, path);
    if (!path.empty()) return path;
    {
      std::lock_guard<PluginMutex> lock(stillMutex);
      if (!chosenCubePath.empty()) return chosenCubePath;
    }
    if (shotMatch) {
      std::lock_guard<PluginMutex> slock(sharedDialogMutex());
      return sharedChosenCubePath();
    }
    return {};
  }

  // Auto-detect the selected built-in material (skin, foliage, sky, etc.)
  // directly from the balanced frame so targeted matching works standalone
  // without requiring a manual point pick.
  void autoDetectPatch(int patchIndex, OFX::Clip *source, double time,
                       bool explicitTrigger = true) {
    if (patchIndex < 0 || patchIndex >= int(patches.size())) return;
    auto &p = patches[size_t(patchIndex)];
    auto *status = effect.fetchStringParam("referenceStatus");
    int choice = 0;
    p.preset->getValue(choice);
    if (choice <= 0) {
      status->setValue("Choose a Skin or material Target Preset first, then press Find Colour Again.");
      return;
    }
    if (!source) {
      status->setValue("Source frame is unavailable for auto-detection.");
      return;
    }
    int encoding = 0;
    effect.fetchChoiceParam("referenceEncoding")->getValue(encoding);
    const auto &mc = memoryColours()[size_t(choice - 1)];
    const RGB target = memoryColour(choice - 1, encoding == 1);
    const int family = mc.skin ? 0 : choice;
    try {
      std::unique_ptr<OFX::Image> src(source->fetchImage(time));
      if (!src) {
        status->setValue("Source frame is unavailable for auto-detection.");
        return;
      }
      const auto s = src->getBounds();
      const int sw = s.x2 - s.x1, sh = s.y2 - s.y1;
      if (sw < 1 || sh < 1) {
        status->setValue("Source frame is empty.");
        return;
      }
      const auto dens = densityAt(time);
      auto readSource = [&](int x, int y, RGB &v) {
        return readHostPixel(*src, x, y, v);
      };
      const AutoDetectSample det =
          autoDetectMemoryColour(sw, sh, readSource, dens, choice - 1);
      effect.beginEditBlock("Auto-detect target colour");
      p.to->setValue(target[0], target[1], target[2]);
      if (!det.found) {
        p.width->setValue(mc.range);
        if (patchAutoDetected[patchIndex] || explicitTrigger)
          p.mode->setValue(0);
        effect.endEditBlock();
        status->setValue("No " + std::string(mc.name) +
                         " pixels detected automatically in this frame — try another frame or choose another target.");
        return;
      }
      p.from->setValue(det.medianBalanced[0], det.medianBalanced[1], det.medianBalanced[2]);
      p.width->setValue(det.range);
      p.tone->setValue(det.toneRange);
      p.mode->setValue(1);
      const Key centre = targetKey(det.medianBalanced);
      sampleAutoKeepColours(source, time, &centre, det.range, det.toneRange);
      effect.endEditBlock();
      patchAutoDetected[patchIndex] = true;
      patchAutoFamily[patchIndex] = family;
      char buf[220];
      std::snprintf(buf, sizeof buf,
                    "Auto-detected %s (%.1f%% of frame, range %.2f, tone %.1f). "
                    "Check Show Affected Colours.",
                    mc.name, det.coveragePct, det.range, det.toneRange);
      status->setValue(buf);
    } catch (const std::exception &e) {
      status->setValue(std::string("Auto-detect failed: ") + e.what());
    } catch (...) {
      status->setValue("Auto-detect failed on this frame.");
    }
  }

  // A built-in target fills the Target swatch (in the reference encoding)
  // and auto-detects the material from the balanced frame when no manual
  // Sample Colour has been picked (or when switching material families).
  void applyTargetPreset(const std::string &patchId, OFX::Clip *source = nullptr,
                         double time = 0.0) {
    auto *status = effect.fetchStringParam("referenceStatus");
    for (size_t i = 0; i < patches.size(); ++i) {
      if ("matchPatch" + std::to_string(i + 1) != patchId) continue;
      auto &p = patches[i];
      int choice = 0;
      p.preset->getValue(choice);
      if (choice <= 0) {
        status->setValue("Patch " + std::to_string(i + 1) +
                         ": using custom or reference Target Colour.");
        return;
      }
      int encoding = 0;
      effect.fetchChoiceParam("referenceEncoding")->getValue(encoding);
      const auto &mc = memoryColours()[size_t(choice - 1)];
      const int family = mc.skin ? 0 : choice;
      const RGB from = colour(p.from, time);
      const bool needsDetect =
          isDefaultSwatch(from) ||
          (patchAutoDetected[i] && patchAutoFamily[i] != family);
      if (needsDetect && source) {
        autoDetectPatch(int(i), source, time, false);
        return;
      }
      const RGB t = memoryColour(choice - 1, encoding == 1);
      const bool hasSource = !isDefaultSwatch(from);
      effect.beginEditBlock("Built-in target");
      p.to->setValue(t[0], t[1], t[2]);
      if (!patchAutoDetected[i]) {
        double curW = 0.12;
        p.width->getValue(curW);
        if (curW < mc.range) p.width->setValue(mc.range);
      }
      if (hasSource) {
        int curMode = 0;
        p.mode->getValue(curMode);
        if (curMode == 0) p.mode->setValue(1);
        int kc = 0;
        keepCount->getValue(kc);
        if (kc == 0 && source) {
          const Key fk = targetKey(from);
          sampleAutoKeepColours(source, time, &fk,
                                float(p.width->getValueAtTime(time)),
                                float(p.tone->getValueAtTime(time)));
        }
      }
      effect.endEditBlock();
      if (hasSource) {
        status->setValue("Patch " + std::to_string(i + 1) + " active: guiding to " +
                         mc.name + ". Toggle 'Show Affected Colours' to inspect.");
      } else {
        status->setValue("Target set to " + std::string(mc.name) +
                         ". Press Find Colour Again on a representative frame.");
      }
    }
  }

  // Native eyedropper handler for Sample Colour: measures the frame-wide
  // material spread around the picked colour so shadowed/highlighted skin or
  // multiple faces stay bundled together, auto-samples keep colours, and
  // activates matching as soon as a target is chosen.
  void onSourceEdited(int patchIndex, OFX::Clip *source, double time) {
    if (patchIndex < 0 || patchIndex >= int(patches.size())) return;
    patchAutoDetected[patchIndex] = false;
    patchAutoFamily[patchIndex] = -1;
    auto &p = patches[size_t(patchIndex)];
    auto *status = effect.fetchStringParam("referenceStatus");
    const RGB from = colour(p.from, time);
    const RGB to = colour(p.to, time);
    int preset = 0, mode = 0;
    p.preset->getValue(preset);
    p.mode->getValue(mode);
    const Key fk = targetKey(from);
    ExpandedSample spread;
    if (source) {
      try {
        std::unique_ptr<OFX::Image> src(source->fetchImage(time));
        if (src) {
          const auto s = src->getBounds();
          const int sw = s.x2 - s.x1, sh = s.y2 - s.y1;
          if (sw > 0 && sh > 0) {
            const auto dens = densityAt(time);
            auto readSource = [&](int x, int y, RGB &v) {
              return readHostPixel(*src, x, y, v);
            };
            spread = expandSampleFromFrame(sw, sh, readSource, dens, from);
          }
        }
      } catch (...) {
      }
    }
    const bool hasTarget = preset > 0 || !isDefaultSwatch(to);
    effect.beginEditBlock("Sample match colour");
    p.width->setValue(spread.range);
    p.tone->setValue(spread.toneRange);
    sampleAutoKeepColours(source, time, &fk, spread.range, spread.toneRange);
    if (mode == 0 && hasTarget) {
      p.mode->setValue(1);
      mode = 1;
    }
    effect.endEditBlock();
    const std::string slotName = "Patch " + std::to_string(patchIndex + 1);
    if (mode == 1) {
      std::string targetName =
          preset > 0 ? std::string(memoryColours()[size_t(preset - 1)].name)
                     : std::string("Target Colour");
      char buf[220];
      std::snprintf(buf, sizeof buf,
                    "%s active: matching to %s (auto spread: range %.2f, tone %.1f). "
                    "Toggle 'Show Affected Colours' to inspect.",
                    slotName.c_str(), targetName.c_str(), spread.range, spread.toneRange);
      status->setValue(buf);
    } else if (mode == 2) {
      status->setValue(slotName + " active: protecting sampled colour from shifts.");
    } else {
      status->setValue(slotName +
                       " sampled (wide tone coverage set). Now pick a Target Preset or Target Colour.");
    }
  }

  // Native eyedropper handler for Target Colour: switches preset to Custom
  // and activates matching when a Sample Colour has already been picked.
  void onTargetEdited(int patchIndex, OFX::Clip *source, double time) {
    if (patchIndex < 0 || patchIndex >= int(patches.size())) return;
    auto &p = patches[size_t(patchIndex)];
    auto *status = effect.fetchStringParam("referenceStatus");
    const RGB from = colour(p.from, time);
    const bool hasSource = !isDefaultSwatch(from);
    int mode = 0;
    p.mode->getValue(mode);
    effect.beginEditBlock("Target match colour");
    p.preset->setValue(0);
    if (mode == 0 && hasSource) {
      p.mode->setValue(1);
      mode = 1;
      int kc = 0;
      keepCount->getValue(kc);
      if (kc == 0 && source) {
        const Key fk = targetKey(from);
        sampleAutoKeepColours(source, time, &fk,
                              float(p.width->getValueAtTime(time)),
                              float(p.tone->getValueAtTime(time)));
      }
    }
    effect.endEditBlock();
    const std::string slotName = "Patch " + std::to_string(patchIndex + 1);
    if (mode == 1) {
      status->setValue(slotName + " active: matching Sample Colour to custom Target Colour.");
    } else {
      status->setValue("Custom Target Colour set. Now eyedropper 'Sample Colour' on the subject.");
    }
  }

  // Render the loaded Reference Still (or connected Reference clip) into the
  // right half [splitX..fullW) of a side-by-side picker view (bottom-up RGBA
  // float rows matching OFX image memory). Works on every host/GPU without
  // requiring an OpenGL viewer overlay.
  bool fillReferenceSplitRightHalf(double time, int fullW, int fullH,
                                   int splitX, std::vector<float> &rightRGBA,
                                   int &rightW, std::string *errOut = nullptr) const {
    rightW = fullW - splitX;
    if (rightW <= 0 || fullH <= 0) return false;
    try {
      const std::string path = effectiveStillPath(time);
      std::shared_ptr<const Still> still;
      std::unique_ptr<OFX::Image> refImg;
      if (!path.empty()) {
        still = loadStillCached(path);
      } else if (reference && reference->isConnected()) {
        refImg.reset(reference->fetchImage(time));
      }
      if (!still && !refImg) {
        if (errOut) *errOut = "Choose a Reference Still (PNG or JPEG) first.";
        return false;
      }
      int encoding = 0;
      effect.fetchChoiceParam("referenceEncoding")->getValue(encoding);
      const bool linearize = (encoding == 1);
      int rw = still ? still->width : (refImg->getBounds().x2 - refImg->getBounds().x1);
      int rh = still ? still->height : (refImg->getBounds().y2 - refImg->getBounds().y1);
      if (rw <= 0 || rh <= 0) return false;

      // Aspect-fit the reference image inside [2..rightW) x [0..fullH).
      const int dividerW = std::min(2, rightW);
      const int availW = std::max(1, rightW - dividerW);
      const double scale = std::min(double(availW) / double(rw),
                                    double(fullH) / double(rh));
      const int drawW = std::max(1, int(std::round(rw * scale)));
      const int drawH = std::max(1, int(std::round(rh * scale)));
      const int offX = dividerW + (availW - drawW) / 2;
      const int offY = (fullH - drawH) / 2;

      rightRGBA.assign(size_t(rightW) * size_t(fullH) * 4u, 0.0f);
      for (int y = 0; y < fullH; ++y) {
        float *rowPtr = rightRGBA.data() + size_t(y) * size_t(rightW) * 4u;
        for (int c = 0; c < dividerW; ++c) {
          rowPtr[c * 4 + 0] = 0.85f;
          rowPtr[c * 4 + 1] = 0.85f;
          rowPtr[c * 4 + 2] = 0.85f;
          rowPtr[c * 4 + 3] = 1.0f;
        }
        const bool inY = (y >= offY && y < offY + drawH);
        const int sy = inY ? std::clamp(int((double(y - offY) + 0.5) * rh / drawH), 0, rh - 1) : 0;
        for (int c = dividerW; c < rightW; ++c) {
          if (inY && c >= offX && c < offX + drawW) {
            const int sx = std::clamp(int((double(c - offX) + 0.5) * rw / drawW), 0, rw - 1);
            RGB px{0.04f, 0.04f, 0.04f};
            bool ok = still ? still->read(sx, sy, linearize, px)
                            : readHostPixel(*refImg, sx, sy, px);
            if (!ok) px = {0.04f, 0.04f, 0.04f};
            rowPtr[c * 4 + 0] = px[0];
            rowPtr[c * 4 + 1] = px[1];
            rowPtr[c * 4 + 2] = px[2];
            rowPtr[c * 4 + 3] = 1.0f;
          } else {
            rowPtr[c * 4 + 0] = 0.04f;
            rowPtr[c * 4 + 1] = 0.04f;
            rowPtr[c * 4 + 2] = 0.04f;
            rowPtr[c * 4 + 3] = 1.0f;
          }
        }
      }
      return true;
    } catch (const std::exception &e) {
      if (errOut) *errOut = e.what();
      return false;
    } catch (...) {
      if (errOut) *errOut = "Could not load the reference still.";
      return false;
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
      if (hueCurve) {
        std::string curveText;
        hueCurve->getValueAtTime(time, curveText);
        if (parseHueCalibration(curveText, out.hueRot, out.hueSat))
          out.hueOn = 1;
      }
    }
    if (shotMatch && enabled->getValueAtTime(time)) {
      std::string text;
      shotMatch->getValueAtTime(time, text);
      bool usedLive = false;
      {
        std::lock_guard<PluginMutex> lock(liveMatchMutex);
        if (hasLiveMatch && text == liveMatchBaseText) {
          out.scaleRed = liveMatch.scaleRed;
          out.scaleBlue = liveMatch.scaleBlue;
          out.offsetRed = liveMatch.offsetRed;
          out.offsetBlue = liveMatch.offsetBlue;
          out.hueOn = liveMatch.hueOn;
          if (liveMatch.hueOn) {
            std::copy_n(liveMatch.hueRot, 12, out.hueRot);
            std::copy_n(liveMatch.hueSat, 12, out.hueSat);
          }
          usedLive = true;
        }
      }
      if (!usedLive && !text.empty()) fbshot::readMatch(text, out);
    }
    const auto dens = densityAt(time);
    float widthSum = 0;
    int widthCount = 0;
    for (const auto &p : patches) {
      int mode = 0;
      p.mode->getValueAtTime(time, mode);
      if (!mode)
        continue;
      // Source swatch stores the balanced colour directly (WYSIWYG with host
      // viewer eyedroppers after Auto Balance), matching the kernel's balanced
      // key without applying Auto Balance a second time.
      Key from = targetKey(colour(p.from, time));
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

  void exportCube(double time, bool promptIfEmpty = true) {
    auto *status = effect.fetchStringParam("referenceStatus");
    try {
      std::string path = effectiveCubePath(time);
      if (path.empty() && promptIfEmpty) {
        if (!fbfile::pickCubeSavePath("", path)) {
          status->setValue("LUT export cancelled.");
          return;
        }
        effect.fetchStringParam("referenceCubePath")->setValue(path);
        setChosenCubePath(path);
      }
      auto match = settings(time);
      match.coverage = 0;
      saveCube(path, match, densityAt(time));
      status->setValue("Exported LUT: " + fbfile::displayName(path));
      OFX::Log::print("[FadedBalancerUnified] Exported 3D LUT to %s", path.c_str());
    } catch (const std::exception &e) {
      status->setValue(e.what());
      OFX::Log::error(true, "[FadedBalancerUnified] LUT export failed: %s", e.what());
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
               bool showPicker = false, WholeFrameFit *copyFit = nullptr) {
    auto *status = effect.fetchStringParam("referenceStatus");
    try {
      std::unique_ptr<OFX::Image> src(source->fetchImage(time)), ref;
      std::unique_ptr<Still> still;
      const std::string path = effectiveStillPath(time);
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
        const auto dens = densityAt(time);
        const auto fit = fitWholeFrame(sw, sh, readSource, dens, rw, rh, readReference);
        if (copyFit) { *copyFit = fit; return; }
        const auto &cal = fit.hue;
        double curStrength = 0.0;
        amount->getValue(curStrength);
        effect.beginEditBlock("Match whole frame");
        scale->setValue(fit.gains[0], fit.gains[1]);
        offset->setValue(fit.shifts[0], fit.shifts[1]);
        if (hueCurve)
          hueCurve->setValue(cal.valid ? formatHueCalibration(cal) : std::string());
        if (curStrength < 0.01) amount->setValue(0.75);
        enabled->setValue(true);
        effect.endEditBlock();
        if (cal.valid) {
          char limited[96] = "";
          if (cal.limitedSectors > 0)
            std::snprintf(limited, sizeof limited,
                          " %d held back: little colour survives to stretch.",
                          cal.limitedSectors);
          char buf[320];
          std::snprintf(buf, sizeof buf,
                        "%s active: %d/12 hue sectors matched "
                        "(avg hue shift %.1f deg, chroma %.2fx).%s Adjust Whole-Frame Strength.",
                        cal.aligned ? "Aligned chart/frame calibration"
                                    : "Unaligned gamut guide",
                        cal.matchedSectors, cal.meanRotDeg, cal.meanSat, limited);
          status->setValue(buf);
        } else {
          status->setValue("Palette only. Too few shared hues to match individual colours. Check neutrals or lower Whole-Frame Strength.");
        }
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
        RGB balancedA = a;
        fbdensity::applyBalance(dens, balancedA[0], balancedA[1], balancedA[2]);
        effect.beginEditBlock("Sample patch pair");
        p.from->setValue(balancedA[0], balancedA[1], balancedA[2]);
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
      if (copyFit) throw;
      status->setValue(e.what());
    }
  }
};
} // namespace fbmatch
