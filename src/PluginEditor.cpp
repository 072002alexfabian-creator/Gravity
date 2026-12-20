#include "PluginEditor.h"
#include "../engine/dsp.h"
#include <cmath>
#if GRAVITY_HAS_FONTS
#include <BinaryData.h>
#endif

using namespace gravity;

static const char* kTypeNames[4] = {"KICK", "SNARE", "CLAP", "HI-HAT"};
static const char* kKnobNames[4] = {"CLEAN", "ATTACK", "PAN", "TUNE"};

// orden visual de las perillas (franja AJUSTES): 0 CLEAN, 1 PAN, 2 ATTACK, 3 TUNE
static const char* kKnobLabel[4] = {"CLEAN", "PAN", "ATTACK", "TUNE"};
static constexpr float kRowDy = 180.f;  // la segunda fila baja para dejar sitio a la franja AJUSTES (68) y a la fila LOW-END (112)
static constexpr float kDesignH = 690.f;

GravityEditor::GravityEditor(GravityProcessor& p) : AudioProcessorEditor(&p), proc(p) {
    (void)kKnobNames;
    prm = proc.getParams();
    eq = proc.getEq();
#if GRAVITY_HAS_FONTS
    titleFace = juce::Typeface::createSystemTypefaceFor(BinaryData::TitanOne_ttf, BinaryData::TitanOne_ttfSize);
    bodyFace = juce::Typeface::createSystemTypefaceFor(BinaryData::LilitaOne_ttf, BinaryData::LilitaOne_ttfSize);
#endif
    addChildComponent(editor);
    editor.setJustification(juce::Justification::centred);
    editor.setBorder(juce::BorderSize<int>(0));
    editor.setInputRestrictions(6, "0123456789.-+LRlr");
    editor.onReturnKey = [this] { finishEdit(true); };
    editor.onEscapeKey = [this] { finishEdit(false); };
    editor.onFocusLost = [this] { finishEdit(true); };
    setResizable(true, true);
    setResizeLimits(480, 460, 1440, 1380);
    getConstrainer()->setFixedAspectRatio(720.0 / 690.0);
    setSize(720, 690);
    proc.onViewChanged = [this] { repaint(); };
    startTimerHz(30);
}

GravityEditor::~GravityEditor() { proc.onViewChanged = nullptr; stopTimer(); }

void GravityEditor::timerCallback() {
    const auto v = proc.getView();
    if (v.status == GravityProcessor::Status::Analyzing || v.status == GravityProcessor::Status::Cloning || v.playing) repaint();
}

void GravityEditor::resized() { scale = (float)getWidth() / 720.f; if (editing >= 0) startEdit(editing); }

// ------------------------------------------------------------------ utilidades de dibujo
GravityEditor::Skin GravityEditor::makeSkin() const {
    using juce::Colour;
    auto c = [](const char* h) { return Colour::fromString(juce::String("FF") + h); };
    Skin s;
    const Colour lime = c("CCFF00"), off = c("F1F1EC"), blk = c("0A0A0A"), dk = c("111214");
    s.waveHit = lime;
    s.logoA = lime;
    if (!proc.isDark()) {
        s.bg = off; s.card = c("F7F7F2"); s.ink = blk; s.text = blk; s.well = dk; s.wellBorder = blk;
        s.waveRest = off.withAlpha(0.55f); s.waveHit = lime;
        s.chipBg = off; s.chipFg = blk; s.escBg = dk; s.escLabel = off; s.escVal = lime;
        s.footBg = dk; s.footFg = off; s.keyLight = off; s.keyDark = c("3A3D42"); s.noteBg = lime;
        s.logoB = off; s.skinBg = dk; s.skinFg = off; s.fadeFill = off.withAlpha(0.12f); s.fadeLine = off;
        s.eqGrid = off.withAlpha(0.10f); s.eqZero = off.withAlpha(0.35f); s.eqLabel = off.withAlpha(0.65f); s.nodeBg = off;
    } else {
        s.bg = dk; s.card = c("1C1E22"); s.ink = off; s.text = off; s.well = off; s.wellBorder = off;
        s.waveRest = blk.withAlpha(0.40f); s.waveHit = blk;
        s.chipBg = c("2A2D32"); s.chipFg = off; s.escBg = off; s.escLabel = blk; s.escVal = blk;
        s.footBg = off; s.footFg = blk; s.keyLight = dk; s.keyDark = c("8E918A"); s.noteBg = blk;
        s.logoB = dk; s.skinBg = off; s.skinFg = blk; s.fadeFill = blk.withAlpha(0.10f); s.fadeLine = blk;
        s.eqGrid = blk.withAlpha(0.12f); s.eqZero = blk.withAlpha(0.40f); s.eqLabel = blk.withAlpha(0.65f); s.nodeBg = c("D8D8D1");
    }
    return s;
}

juce::Font GravityEditor::titleFont(float h) const {
    if (titleFace != nullptr) return juce::Font(juce::FontOptions(titleFace).withHeight(h));
    return juce::Font(juce::FontOptions(juce::String("Arial Black"), h, juce::Font::bold));
}
juce::Font GravityEditor::bodyFont(float h) const {
    if (bodyFace != nullptr) return juce::Font(juce::FontOptions(bodyFace).withHeight(h));
    return juce::Font(juce::FontOptions(juce::String("Arial Rounded MT Bold"), h, juce::Font::bold));
}
float GravityEditor::textWidth(const juce::Font& f, const juce::String& t) {
    juce::GlyphArrangement ga;
    ga.addLineOfText(f, t, 0.f, 0.f);
    return ga.getBoundingBox(0, -1, true).getWidth();
}

void GravityEditor::card(juce::Graphics& g, Rc r, const Skin& s, float sh) {
    g.setColour(s.ink);
    g.fillRoundedRectangle(r.translated(sh, sh), 16.f);
    g.setColour(s.card);
    g.fillRoundedRectangle(r, 16.f);
    g.setColour(s.ink);
    g.drawRoundedRectangle(r.reduced(1.5f), 14.5f, 3.f);
}

void GravityEditor::pill(juce::Graphics& g, Rc r, juce::Colour fill, juce::Colour border, float bw, const juce::String& text, float fh, juce::Colour tc) {
    g.setColour(fill);
    g.fillRoundedRectangle(r, r.getHeight() / 2);
    if (bw > 0) { g.setColour(border); g.drawRoundedRectangle(r.reduced(bw / 2), r.getHeight() / 2 - bw / 2, bw); }
    g.setColour(tc);
    auto f = bodyFont(fh);
    const float w = textWidth(f, text), avail = r.getWidth() - 2 * bw - 8;
    if (w > avail && w > 0) f = bodyFont(fh * avail / w);
    g.setFont(f);
    g.drawText(text, r.reduced(bw + 2, 0), juce::Justification::centred, false);
}

void GravityEditor::strokedText(juce::Graphics& g, const juce::String& t, juce::Font f, float x, float baseline, juce::Colour fill, juce::Colour stroke, float sw) {
    juce::GlyphArrangement ga;
    ga.addLineOfText(f, t, x, baseline);
    juce::Path p;
    ga.createPath(p);
    g.setColour(stroke);
    g.strokePath(p, juce::PathStrokeType(sw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(fill);
    g.fillPath(p);
}

// ------------------------------------------------------------------ geometria
GravityEditor::Rc GravityEditor::rChip(int i) {
    const float cw = 152.f, rh = 61.f, gap = 8.f;
    return {375.f + (float)(i % 2) * (cw + gap), 123.f + (float)(i / 2) * (rh + gap), cw, rh};
}
// ---- fila LOW-END: 9 mandos (indices 4..12) y 4 etiquetas/interruptores
struct LowDef { const char* label; float lo, hi; bool lg; float def; const char* unit; int dec; bool pct; bool sign; };
static const LowDef kLow[9] = {
    {"FREQ", 30.f, 120.f, false, 48.f, "Hz", 0, false, false},   {"DECAY", 60.f, 1500.f, true, 320.f, "ms", 0, false, false},
    {"MIX", 0.f, 1.f, false, 0.f, "%", 0, true, false},          {"WT POS", 0.f, 1.f, false, 0.f, "%", 0, true, false},
    {"GAIN", 0.f, 12.f, false, 3.5f, "dB", 1, false, true},      {"Q", 0.3f, 4.f, true, 1.2f, "", 1, false, false},
    {"CEIL", -12.f, 0.f, false, -0.3f, "dB", 1, false, true},    {"CLIP", 0.f, 1.f, false, 0.f, "%", 0, true, false},
    {"PITCH", -100.f, 100.f, false, 0.f, "ct", 0, false, true}};
static float lowGet(const GravityProcessor::Params& p, int j) {
    switch (j) {
        case 0: return p.low.subFreq; case 1: return p.low.subDecayMs; case 2: return p.low.subMix; case 3: return p.low.wtPos;
        case 4: return p.low.boostGainDb; case 5: return p.low.boostQ; case 6: return p.low.ceilingDb; case 7: return p.low.clip;
        default: return p.cents;
    }
}
static void lowSet(GravityProcessor::Params& p, int j, float v) {
    const auto& d = kLow[j];
    v = juce::jlimit(d.lo, d.hi, v);
    switch (j) {
        case 0: p.low.subFreq = v; break; case 1: p.low.subDecayMs = v; break; case 2: p.low.subMix = v; break; case 3: p.low.wtPos = v; break;
        case 4: p.low.boostGainDb = v; break; case 5: p.low.boostQ = v; break; case 6: p.low.ceilingDb = v; break; case 7: p.low.clip = v; break;
        default: p.cents = v; break;
    }
}
static float lowNorm(int j, float v) {
    const auto& d = kLow[j];
    v = juce::jlimit(d.lo, d.hi, v);
    return d.lg ? std::log(v / d.lo) / std::log(d.hi / d.lo) : (v - d.lo) / (d.hi - d.lo);
}
static float lowDenorm(int j, float n) {
    const auto& d = kLow[j];
    n = juce::jlimit(0.f, 1.f, n);
    float v = d.lg ? d.lo * std::pow(d.hi / d.lo, n) : d.lo + n * (d.hi - d.lo);
    if (d.pct) v = std::round(v * 100.f) / 100.f;                    // pasos de 1 %
    else if (j == 1) v = std::round(v / 10.f) * 10.f;                 // DECAY de 10 en 10 ms
    else if (d.dec == 0) v = std::round(v);
    else v = std::round(v * 10.f) / 10.f;
    return juce::jlimit(d.lo, d.hi, v);
}
static juce::String lowText(int j, float v) {
    const auto& d = kLow[j];
    if (d.pct) return juce::String((int)std::lround(v * 100.f)) + " %";
    juce::String t = d.dec == 0 ? juce::String((int)std::lround(v)) : juce::String(v, d.dec);
    if (d.sign && v > 0.f) t = "+" + t;
    if (d.sign && v == 0.f && j == 8) t = "+0";
    return d.unit[0] ? t + " " + d.unit : t;
}
static float lowColX(int j) {   // centro de la columna del mando j (0..8)
    if (j < 4) return 18.f + 12.f + 34.f + 68.f * (float)j;
    if (j < 6) return 326.f + 12.f + 31.f + 62.f * (float)(j - 4);
    return 486.f + 12.f + 32.f + 64.f * (float)(j - 6);
}
GravityEditor::Rc GravityEditor::rLowCard(int c) {
    static const float x[3] = {18.f, 326.f, 486.f}, w[3] = {296.f, 148.f, 216.f};
    return {x[c], 352.f, w[c], 96.f};
}
GravityEditor::Rc GravityEditor::rLowPill(int t) {
    switch (t) {
        case 0: return {180.f, 360.f, 44.f, 16.f};   // SENO / MORPH (informativo)
        case 1: return {230.f, 360.f, 72.f, 16.f};   // FASE AUTO
        case 2: return {406.f, 360.f, 56.f, 16.f};   // BOOST
        default: return {636.f, 360.f, 54.f, 16.f};  // DRUMS
    }
}

// franja AJUSTES (coordenadas absolutas): cuatro perillas CLEAN, PAN, ATTACK, TUNE
static float groupX(int i) { return 124.f + 141.f * (float)i; }
GravityEditor::Rc GravityEditor::rKnob(int i) {
    if (i >= 4) return {lowColX(i - 4) - 12.f, 396.f, 24.f, 24.f};
    return {groupX(i) + 49.f, 298.f, 24.f, 24.f};
}
GravityEditor::Rc GravityEditor::rKnobValue(int i) const {
    if (i >= 4) return {lowColX(i - 4) - 30.f, 424.f, 60.f, 16.f};
    return {groupX(i) + 80.f, 301.5f, 50.f, 17.f};
}
GravityEditor::Rc GravityEditor::rEqPill() { return {177.f, 297.f, 48.f, 18.f}; }
float GravityEditor::eqX(float f) const { return 52.5f * (std::log10(std::max(20.f, f)) - 1.295f); }
float GravityEditor::eqF(float x) const { return std::pow(10.f, 1.295f + x / 52.5f); }

float GravityEditor::knobValue(int i) const { if (i >= 4) return lowNorm(i - 4, lowGet(prm, i - 4)); return i == 0 ? prm.clean : (i == 1 ? prm.pan : (i == 2 ? prm.attack : (prm.tune + 12.f) / 24.f)); }
void GravityEditor::setKnob(int i, float v) {
    v = juce::jlimit(0.f, 1.f, v);
    if (i >= 4) { lowSet(prm, i - 4, lowDenorm(i - 4, v)); return; }
    if (i == 0) prm.clean = v;
    else if (i == 1) prm.pan = v;
    else if (i == 2) prm.attack = v;
    else prm.tune = (float)std::lround(v * 24.f - 12.f);   // al arrastrar salta de semitono en semitono
}
juce::String GravityEditor::knobText(int i) const {
    if (i >= 4) return lowText(i - 4, lowGet(prm, i - 4));
    if (i == 1) {
        const int v = (int)std::lround((prm.pan - 0.5f) * 200.f);
        if (v == 0) return {};
        return (v < 0 ? "L" : "R") + juce::String(std::abs(v));
    }
    if (i == 3) {
        const float t = prm.tune;
        if (std::abs(t) < 0.005f) return "0 st";
        juce::String n = std::abs(t - std::round(t)) < 0.005f ? juce::String((int)std::lround(std::abs(t))) : juce::String(std::abs(t), 1);
        return (t > 0 ? "+" : "-") + n + " st";
    }
    return juce::String((int)std::lround(knobValue(i) * 100.f)) + "%";
}
void GravityEditor::resetKnob(int i) {
    if (i >= 4) lowSet(prm, i - 4, kLow[i - 4].def);
    else setKnob(i, (i == 1 || i == 3) ? 0.5f : 0.f);
    commitParams();
}
void GravityEditor::commitParams() { proc.setParams(prm); repaint(); }
void GravityEditor::commitEq() { proc.setEq(eq); repaint(); }

// ------------------------------------------------------------------ pintura
void GravityEditor::paint(juce::Graphics& g) {
    scale = (float)getWidth() / 720.f;
    g.addTransform(juce::AffineTransform::scale(scale));
    const Skin s = makeSkin();
    const auto v = proc.getView();
    juce::Path frame;
    frame.addRoundedRectangle(0.f, 0.f, 720.f, kDesignH, 20.f);
    g.setColour(s.bg);
    g.fillAll();
    g.saveState();
    g.reduceClipRegion(frame);
    g.fillAll(s.bg);
    paintHeader(g, s);
    paintSong(g, s, v);
    paintTypes(g, s, v);
    paintAdjust(g, s);
    paintLowEnd(g, s);
    g.saveState();
    g.addTransform(juce::AffineTransform::translation(0.f, kRowDy));   // segunda fila y pie, mas abajo
    paintShot(g, s, v);
    paintPattern(g, s, v);
    paintClone(g, s, v);
    paintFooter(g, s, v);
    g.restoreState();   // traslacion
    g.restoreState();   // recorte redondeado
    g.setColour(s.ink);
    g.drawRoundedRectangle(2.f, 2.f, 716.f, kDesignH - 4.f, 18.f, 4.f);
}

void GravityEditor::paintHeader(juce::Graphics& g, const Skin& s) {
    // logo con letras alternadas, inclinado -3 grados
    g.saveState();
    g.addTransform(juce::AffineTransform::rotation(-0.0524f, 30.f, 40.f));
    const auto f = titleFont(40.f);
    const juce::String word = "GRAVITY";
    float x = 20.f;
    for (int i = 0; i < word.length(); ++i) {
        const auto ch = word.substring(i, i + 1);
        strokedText(g, ch, f, x, 52.f, i % 2 == 0 ? s.logoA : s.logoB, s.ink, 5.f);
        x += textWidth(f, ch) + 2.f;
    }
    g.restoreState();
    // boton de skin
    const auto r = rSkin();
    pill(g, r, s.skinBg, s.ink, 3.f, proc.isDark() ? "      CLARO" : "      OSCURO", 12.f, s.skinFg);
    g.setColour(s.skinFg);
    const juce::Point<float> c(r.getX() + 20.f, r.getCentreY());
    g.drawEllipse(c.x - 6, c.y - 6, 12, 12, 2.f);
    juce::Path half;
    half.addPieSegment(c.x - 6, c.y - 6, 12, 12, 0.f, juce::MathConstants<float>::pi, 0.f);
    g.fillPath(half);
}

void GravityEditor::paintSong(juce::Graphics& g, const Skin& s, const GravityProcessor::View& v) {
    card(g, rSongCard(), s);
    g.setColour(s.text);
    g.setFont(bodyFont(15.f));
    g.drawText(juce::String::fromUTF8("CANCIÓN"), Rc(33, 93, 120, 22), juce::Justification::centredLeft, false);
    const juce::String nm = v.songName.isEmpty() ? juce::String::fromUTF8("SIN CANCIÓN") : v.songName.toUpperCase();
    pill(g, Rc(333.f - 190.f, 94.f, 190.f, 20.f), juce::Colour(0xFFCCFF00), juce::Colour(0xFF0A0A0A), 2.f, nm, 12.f, juce::Colour(0xFF0A0A0A));

    const auto well = rSongWell();
    g.setColour(s.well);
    g.fillRoundedRectangle(well, 10.f);
    g.setColour(s.wellBorder);
    g.drawRoundedRectangle(well.reduced(1.5f), 8.5f, 3.f);
    const Rc in = well.reduced(9.f, 9.f);  // 282 x 58
    const float cy = in.getCentreY(), amp = 27.f;
    const int cols = 300;
    juce::Path rest, hit;
    std::vector<char> isHit((size_t)cols, 0);
    if (!v.songPeaks.empty() && v.bpm > 0 && !v.pattern.empty() && v.regionSeconds > 0) {
        const double beat = 60.0 / v.bpm, patLen = v.bars * 4.0 * beat, t0 = v.gridOffset + v.barPhase * beat;
        for (int k = 0; t0 + k * patLen < v.regionSeconds; ++k)
            for (auto& n : v.pattern) {
                const double t = t0 + k * patLen + n.step * beat / 4.0;
                if (t < 0 || t >= v.regionSeconds) continue;
                const int c0 = (int)(t / v.regionSeconds * cols);
                const int c1 = (int)((t + (getTypeIsBass() ? 0.35 : 0.10)) / v.regionSeconds * cols);
                for (int c = c0; c <= c1 && c < cols; ++c) isHit[(size_t)c] = 1;
            }
    }
    const bool have = !v.songPeaks.empty();
    bool inHit = false;
    for (int c = 0; c < cols; ++c) {
        const float x = in.getX() + in.getWidth() * (float)c / (float)(cols - 1);
        const float pk = have ? v.songPeaks[(size_t)c] : 0.10f + 0.07f * std::abs(std::sin(c * 0.045f));
        const float y = cy + (c % 2 == 0 ? -1.f : 1.f) * pk * amp;
        if (c == 0) rest.startNewSubPath(x, y); else rest.lineTo(x, y);
        if (isHit[(size_t)c]) { if (!inHit) hit.startNewSubPath(x, y); else hit.lineTo(x, y); inHit = true; }
        else inHit = false;
    }
    g.setColour(s.waveRest);
    g.strokePath(rest, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(s.waveHit);
    g.strokePath(hit, juce::PathStrokeType(2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // tempo y escala
    const juce::Colour ink = juce::Colour(0xFF0A0A0A);
    Rc t1(33, 207, 146, 46), t2(187, 207, 146, 46);
    g.setColour(juce::Colour(0xFFCCFF00));
    g.fillRoundedRectangle(t1, 12.f);
    g.setColour(s.ink);
    g.drawRoundedRectangle(t1.reduced(1.5f), 10.5f, 3.f);
    g.setColour(ink);
    g.setFont(bodyFont(11.f));
    g.drawText("TEMPO", t1.reduced(10, 0), juce::Justification::centredLeft, false);
    g.setFont(bodyFont(18.f));
    g.drawText(v.bpm > 0 ? juce::String((int)std::lround(v.bpm)) + " BPM" : juce::String::fromUTF8("— BPM"), t1.reduced(10, 0), juce::Justification::centredRight, false);
    g.setColour(s.escBg);
    g.fillRoundedRectangle(t2, 12.f);
    g.setColour(s.ink);
    g.drawRoundedRectangle(t2.reduced(1.5f), 10.5f, 3.f);
    g.setColour(s.escLabel);
    g.setFont(bodyFont(11.f));
    g.drawText("ESCALA", t2.reduced(10, 0), juce::Justification::centredLeft, false);
    g.setColour(s.escVal);
    g.setFont(bodyFont(v.keyText.length() > 8 ? 15.f : 18.f));
    g.drawText(v.keyText.isEmpty() ? juce::String::fromUTF8("—") : v.keyText, t2.reduced(10, 0), juce::Justification::centredRight, false);
}

void GravityEditor::paintTypes(juce::Graphics& g, const Skin& s, const GravityProcessor::View& v) {
    card(g, rTypesCard(), s);
    g.setColour(s.text);
    g.setFont(bodyFont(15.f));
    g.drawText(juce::String::fromUTF8("DRUMS EXTRAÍDOS"), Rc(375, 93, 200, 22), juce::Justification::centredLeft, false);
    pill(g, Rc(687.f - 124.f, 94.f, 124.f, 20.f), juce::Colour(0xFFCCFF00), juce::Colour(0xFF0A0A0A), 2.f,
         v.extracted ? juce::String::fromUTF8("4 SONIDOS LISTOS") : juce::String("SIN EXTRAER"), 11.f, juce::Colour(0xFF0A0A0A));
    const int sel = proc.getType();
    for (int i = 0; i < 4; ++i) {
        Rc r = rChip(i);
        const bool on = i == sel;
        const float sh = on ? 5.f : 3.f;
        if (on) r = r.translated(-2.f, -2.f);
        g.setColour(s.ink);
        g.fillRoundedRectangle(r.translated(sh, sh), 12.f);
        g.setColour(on ? juce::Colour(0xFFCCFF00) : s.chipBg);
        g.fillRoundedRectangle(r, 12.f);
        g.setColour(s.ink);
        g.drawRoundedRectangle(r.reduced(1.5f), 10.5f, 3.f);
        g.setColour(on ? juce::Colour(0xFF0A0A0A) : s.chipFg);
        g.setFont(bodyFont(20.f));
        g.drawText(kTypeNames[i], Rc(r.getX(), r.getY() + 8.f, r.getWidth(), 28.f), juce::Justification::centred, false);
        g.setFont(bodyFont(11.f));
        const juce::String cnt = v.extracted ? juce::String(v.typeHits[i]) + " golpes" : juce::String::fromUTF8("— golpes");
        g.drawText(cnt, Rc(r.getX(), r.getY() + 36.f, r.getWidth(), 16.f), juce::Justification::centred, false);
    }
}

// Franja AJUSTES: CLEAN, PAN, ATTACK y TUNE (coordenadas absolutas, entre las dos filas)
void GravityEditor::paintAdjust(juce::Graphics& g, const Skin& s) {
    card(g, Rc(18, 284, 684, 52), s);
    g.setColour(s.text);
    g.setFont(bodyFont(14.f));
    g.drawText("AJUSTES", Rc(32, 284, 80, 52), juce::Justification::centredLeft, false);
    for (int i = 0; i < 4; ++i) {
        const float gx = groupX(i);
        g.setColour(s.text);
        g.setFont(bodyFont(12.f));
        g.drawText(kKnobLabel[i], Rc(gx, 284, 44, 52), juce::Justification::centredRight, false);
        const auto kr = rKnob(i);
        g.setColour(juce::Colour(0xFFCCFF00));
        g.fillEllipse(kr);
        g.setColour(s.ink);
        g.drawEllipse(kr.reduced(1.5f), 3.f);
        const float val = knobValue(i);
        const float ang = juce::degreesToRadians(-135.f + 270.f * val);
        g.setColour(juce::Colour(0xFF0A0A0A));
        g.drawLine(kr.getCentreX(), kr.getCentreY(), kr.getCentreX() + std::sin(ang) * 9.f, kr.getCentreY() - std::cos(ang) * 9.f, 2.6f);
        if (editing == i) continue;
        const auto txt = knobText(i);
        if (txt.isNotEmpty()) {
            g.setColour(s.text);
            g.setFont(bodyFont(12.f));
            g.drawText(txt, rKnobValue(i), juce::Justification::centredLeft, false);
        }
    }
}

// Fila LOW-END: SUB LAYER, 40 HZ y CLIPPER (coordenadas absolutas, entre AJUSTES y la segunda fila)
void GravityEditor::paintLowEnd(juce::Graphics& g, const Skin& s) {
    static const char* titles[3] = {"SUB LAYER", "40 HZ", "CLIPPER"};
    const juce::Colour lime(0xFFCCFF00), blk(0xFF0A0A0A);
    for (int c = 0; c < 3; ++c) {
        const auto r = rLowCard(c);
        card(g, r, s);
        g.setColour(s.text);
        g.setFont(bodyFont(14.f));
        g.drawText(titles[c], Rc(r.getX() + 12.f, 360.f, 100.f, 16.f), juce::Justification::centredLeft, false);
    }
    auto tog = [&](int t, const juce::String& txt, bool on) {
        pill(g, rLowPill(t), on ? lime : juce::Colours::transparentBlack, s.ink, 2.f, txt, 11.f, on ? blk : s.text);
    };
    tog(0, prm.low.wtPos > 0.02f ? "MORPH" : "SENO", true);
    tog(1, "FASE AUTO", prm.low.phaseAuto);
    tog(2, "BOOST", prm.low.boostOn);
    tog(3, "DRUMS", prm.low.drumMode);
    for (int j = 0; j < 9; ++j) {
        const float cx = lowColX(j);
        g.setColour(s.text);
        g.setFont(bodyFont(11.f));
        g.drawText(kLow[j].label, Rc(cx - 34.f, 380.f, 68.f, 13.f), juce::Justification::centred, false);
        const auto kr = rKnob(4 + j);
        g.setColour(lime);
        g.fillEllipse(kr);
        g.setColour(s.ink);
        g.drawEllipse(kr.reduced(1.5f), 3.f);
        const float ang = juce::degreesToRadians(-135.f + 270.f * knobValue(4 + j));
        g.setColour(blk);
        g.drawLine(kr.getCentreX(), kr.getCentreY(), kr.getCentreX() + std::sin(ang) * 9.f, kr.getCentreY() - std::cos(ang) * 9.f, 2.6f);
        if (editing == 4 + j) continue;
        const auto txt = lowText(j, lowGet(prm, j));
        g.setFont(bodyFont(11.f));
        const float tw = textWidth(bodyFont(11.f), txt) + 10.f;
        const Rc chip(cx - tw * 0.5f, 424.f, tw, 15.f);
        g.setColour(lime);
        g.fillRoundedRectangle(chip, 6.f);
        g.setColour(blk);
        g.drawText(txt, chip, juce::Justification::centred, false);
    }
}

bool GravityEditor::getTypeIsBass() const { return proc.getType() == (int)SoundType::Bass; }

void GravityEditor::paintShot(juce::Graphics& g, const Skin& s, const GravityProcessor::View& v) {
    card(g, rShotCard(), s);
    if (eqOpen) { paintEq(g, s); return; }
    g.setColour(s.text);
    g.setFont(bodyFont(14.f));
    g.drawText("ONE-SHOT", Rc(31, 297, 66, 18), juce::Justification::centredLeft, false);
    // boton de escuchar
    const auto pb = rPlay();
    g.setColour(juce::Colour(0xFFCCFF00));
    g.fillEllipse(pb);
    g.setColour(s.ink);
    g.drawEllipse(pb.reduced(1.f), 2.f);
    g.setColour(juce::Colour(0xFF0A0A0A));
    if (v.playing) g.fillRoundedRectangle(pb.getCentreX() - 3.5f, pb.getCentreY() - 3.5f, 7.f, 7.f, 1.f);
    else {
        juce::Path tri;
        tri.addTriangle(pb.getCentreX() - 2.5f, pb.getCentreY() - 4.f, pb.getCentreX() - 2.5f, pb.getCentreY() + 4.f, pb.getCentreX() + 4.f, pb.getCentreY());
        g.fillPath(tri);
    }
    if (v.candCount > 1) {
        const auto cr = rCand();
        pill(g, cr, juce::Colour(0xFFCCFF00), juce::Colour(0xFF0A0A0A), 2.f, "", 10.f, juce::Colour(0xFF0A0A0A));
        g.setColour(juce::Colour(0xFF0A0A0A));
        g.setFont(bodyFont(10.f));
        auto two = [](int x) { return juce::String(x).paddedLeft('0', 2); };
        g.drawText(two(v.candIdx + 1) + "/" + two(v.candCount), cr.reduced(10.f, 0.f), juce::Justification::centred, false);
        juce::Path l, r;
        l.addTriangle(cr.getX() + 8.f, cr.getCentreY(), cr.getX() + 12.f, cr.getCentreY() - 3.f, cr.getX() + 12.f, cr.getCentreY() + 3.f);
        r.addTriangle(cr.getRight() - 8.f, cr.getCentreY(), cr.getRight() - 12.f, cr.getCentreY() - 3.f, cr.getRight() - 12.f, cr.getCentreY() + 3.f);
        g.fillPath(l);
        g.fillPath(r);
    }
    const auto well = rShotWell();
    g.setColour(s.well);
    g.fillRoundedRectangle(well, 10.f);
    g.setColour(s.wellBorder);
    g.drawRoundedRectangle(well.reduced(1.5f), 8.5f, 3.f);
    const auto in = rShotInner();
    const float fx = in.getX(), fy = in.getY();
    const float fiX = prm.fadeIn * 180.f, foX = (1.f - prm.fadeOut) * 180.f;
    // sombras de fade
    juce::Path sh1, sh2;
    sh1.addTriangle(fx, fy, fx + fiX, fy, fx, fy + 108.f);
    sh2.addTriangle(fx + foX, fy, fx + 180.f, fy, fx + 180.f, fy + 108.f);
    g.setColour(s.fadeFill);
    if (fiX > 1) g.fillPath(sh1);
    if (foX < 179) g.fillPath(sh2);
    // onda
    juce::Path wv;
    const bool have = !v.shotPeaks.empty();
    for (int c = 0; c < 180; ++c) {
        const float val = have ? v.shotPeaks[(size_t)c] : 0.35f * std::sin(c * 0.25f) * std::exp(-c / 80.f);
        const float x = fx + (float)c, y = fy + 54.f - val * 46.f;
        if (c == 0) wv.startNewSubPath(x, y); else wv.lineTo(x, y);
    }
    g.setColour(s.waveHit);
    g.strokePath(wv, juce::PathStrokeType(2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(s.fadeLine);
    g.drawLine(fx, fy + 108.f, fx + fiX, fy + 6.f, 1.5f);
    g.drawLine(fx + foX, fy + 6.f, fx + 180.f, fy + 108.f, 1.5f);
    for (float hx : {fx + fiX, fx + foX}) {
        g.setColour(juce::Colour(0xFFCCFF00));
        g.fillEllipse(hx - 5.5f, fy + 0.5f, 11.f, 11.f);
        g.setColour(juce::Colour(0xFF0A0A0A));
        g.drawEllipse(hx - 5.5f, fy + 0.5f, 11.f, 11.f, 2.f);
    }
    // pastilla LIMPIO / ORIG sobre la esquina del one-shot
    if (v.hasShot)
        pill(g, rClean(), v.synthApplied ? juce::Colour(0xFFCCFF00) : s.chipBg, juce::Colour(0xFF0A0A0A), 2.f,
             prm.synth < 0.01f ? "REAL" : (prm.synth > 0.99f ? "SINT." : "MIX"), 9.f, v.synthApplied ? juce::Colour(0xFF0A0A0A) : s.chipFg);
    // pastilla EQ en el encabezado
    const auto ar = rEqPill();
    g.setColour(s.ink);
    g.fillRoundedRectangle(ar.translated(1.f, 1.f), 9.f);
    g.setColour(juce::Colour(0xFFCCFF00));
    g.fillRoundedRectangle(ar, 9.f);
    g.setColour(s.ink);
    g.drawRoundedRectangle(ar.reduced(1.f), 8.f, 2.f);
    g.setColour(juce::Colour(0xFF0A0A0A));
    g.setFont(bodyFont(10.f));
    g.drawText("EQ", Rc(ar.getX() + 8.f, ar.getY(), 20.f, ar.getHeight()), juce::Justification::centredLeft, false);
    juce::Path chev;
    const float ccx = ar.getRight() - 12.f, ccy = ar.getCentreY();
    chev.startNewSubPath(ccx - 3.5f, ccy - 1.8f);
    chev.lineTo(ccx, ccy + 2.f);
    chev.lineTo(ccx + 3.5f, ccy - 1.8f);
    g.strokePath(chev, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void GravityEditor::paintEq(juce::Graphics& g, const Skin& s) {
    g.setColour(s.text);
    g.setFont(bodyFont(14.f));
    g.drawText("EQ", Rc(31, 297, 30, 18), juce::Justification::centredLeft, false);
    pill(g, Rc(58, 298, 44, 16), juce::Colour(0xFFCCFF00), juce::Colour(0xFF0A0A0A), 2.f, juce::String((int)eq.size()) + "/8", 10.f, juce::Colour(0xFF0A0A0A));
    const char* sym[3] = {"+", "-", "x"};
    for (int i = 0; i < 3; ++i) {
        const auto r = rEqBtn(i);
        g.setColour(juce::Colour(0xFFCCFF00));
        g.fillEllipse(r);
        g.setColour(s.ink);
        g.drawEllipse(r.reduced(1.f), 2.f);
        g.setColour(juce::Colour(0xFF0A0A0A));
        const float cx = r.getCentreX(), cy = r.getCentreY();
        if (i == 0) { g.drawLine(cx - 3.5f, cy, cx + 3.5f, cy, 2.f); g.drawLine(cx, cy - 3.5f, cx, cy + 3.5f, 2.f); }
        else if (i == 1) g.drawLine(cx - 3.5f, cy, cx + 3.5f, cy, 2.f);
        else { g.drawLine(cx - 3.f, cy - 3.f, cx + 3.f, cy + 3.f, 2.f); g.drawLine(cx - 3.f, cy + 3.f, cx + 3.f, cy - 3.f, 2.f); }
        (void)sym;
    }
    // tipos de filtro (para la banda elegida)
    const int curType = (selBand >= 0 && selBand < (int)eq.size()) ? eq[(size_t)selBand].type : -1;
    for (int i = 0; i < 6; ++i) {
        const auto r = rEqType(i);
        const bool on = i == curType;
        g.setColour(on ? juce::Colour(0xFFCCFF00) : s.chipBg);
        g.fillRoundedRectangle(r, 5.f);
        g.setColour(s.ink);
        g.drawRoundedRectangle(r.reduced(1.f), 4.f, 2.f);
        juce::Path p;
        const float x0 = r.getCentreX() - 7.f, y0 = r.getCentreY() - 4.f;
        switch (i) {
            case 0: p.startNewSubPath(x0, y0 + 8); p.cubicTo(x0 + 4, y0 + 8, x0 + 4, y0, x0 + 7, y0); p.cubicTo(x0 + 10, y0, x0 + 10, y0 + 8, x0 + 14, y0 + 8); break;
            case 1: p.startNewSubPath(x0, y0); p.lineTo(x0 + 5, y0); p.lineTo(x0 + 9, y0 + 8); p.lineTo(x0 + 14, y0 + 8); break;
            case 2: p.startNewSubPath(x0, y0 + 8); p.lineTo(x0 + 5, y0 + 8); p.lineTo(x0 + 9, y0); p.lineTo(x0 + 14, y0); break;
            case 3: p.startNewSubPath(x0, y0 + 8); p.lineTo(x0 + 6, y0 + 8); p.lineTo(x0 + 9, y0); p.lineTo(x0 + 14, y0); break;
            case 4: p.startNewSubPath(x0, y0); p.lineTo(x0 + 5, y0); p.lineTo(x0 + 8, y0 + 8); p.lineTo(x0 + 14, y0 + 8); break;
            default: p.startNewSubPath(x0, y0); p.lineTo(x0 + 5, y0); p.lineTo(x0 + 7, y0 + 8); p.lineTo(x0 + 9, y0); p.lineTo(x0 + 14, y0); break;
        }
        g.setColour(juce::Colour(0xFF0A0A0A).withAlpha(on ? 1.f : 0.9f));
        g.setColour(on ? juce::Colour(0xFF0A0A0A) : s.chipFg);
        g.strokePath(p, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    // area de la curva
    const Rc outer(61, 319, 164, 120);
    g.setColour(s.well);
    g.fillRoundedRectangle(outer, 10.f);
    g.setColour(s.wellBorder);
    g.drawRoundedRectangle(outer.reduced(1.5f), 8.5f, 3.f);
    const auto in = rEqCurve();
    g.saveState();
    g.reduceClipRegion(in.toNearestInt());
    g.setOrigin(in.getPosition().toInt());
    for (float f : {50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f}) {
        g.setColour(s.eqGrid);
        g.drawVerticalLine((int)eqX(f), 0.f, 114.f);
    }
    g.setColour(s.eqZero);
    g.drawHorizontalLine(57, 0.f, 158.f);
    g.setColour(s.eqLabel);
    g.setFont(bodyFont(8.f));
    g.drawText("+12", Rc(3, 4, 24, 10), juce::Justification::centredLeft, false);
    g.drawText("0", Rc(3, 47, 24, 10), juce::Justification::centredLeft, false);
    g.drawText("-12", Rc(3, 96, 24, 10), juce::Justification::centredLeft, false);
    g.drawText("100", Rc(27, 103, 20, 10), juce::Justification::centred, false);
    g.drawText("1k", Rc(79.5f, 103, 20, 10), juce::Justification::centred, false);
    g.drawText("10k", Rc(132, 103, 20, 10), juce::Justification::centred, false);
    std::vector<dsp::Biquad> bq;
    for (auto& b : eq) bq.push_back(dsp::Biquad::design(b.type, 44100.0, b.freq, b.gainDb, b.q));
    juce::Path curve;
    for (int x = 0; x <= 158; ++x) {
        double db = 0;
        for (auto& b : bq) db += b.magnitudeDb((double)eqF((float)x), 44100.0);
        const float y = juce::jlimit(2.f, 112.f, eqY((float)db));
        if (x == 0) curve.startNewSubPath((float)x, y); else curve.lineTo((float)x, y);
    }
    g.setColour(s.waveHit);
    g.strokePath(curve, juce::PathStrokeType(2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    for (size_t i = 0; i < eq.size(); ++i) {
        const auto& b = eq[i];
        const float nx = eqX(b.freq), ny = (b.type >= 3) ? 57.f : juce::jlimit(8.f, 106.f, eqY(b.gainDb));
        g.setColour((int)i == selBand ? juce::Colour(0xFFCCFF00) : s.nodeBg);
        g.fillEllipse(nx - 7.5f, ny - 7.5f, 15.f, 15.f);
        g.setColour(juce::Colour(0xFF0A0A0A));
        g.drawEllipse(nx - 7.5f, ny - 7.5f, 15.f, 15.f, 2.f);
        g.setFont(bodyFont(9.f));
        g.drawText(juce::String((int)i + 1), Rc(nx - 8.f, ny - 6.f, 16.f, 12.f), juce::Justification::centred, false);
    }
    g.restoreState();
}

void GravityEditor::paintPattern(juce::Graphics& g, const Skin& s, const GravityProcessor::View& v) {
    card(g, rPatCard(), s);
    g.setColour(s.text);
    g.setFont(bodyFont(14.f));
    g.drawText(juce::String::fromUTF8("PATRÓN · ") + kTypeNames[proc.getType()], Rc(263, 297, 150, 18), juce::Justification::centredLeft, false);
    pill(g, Rc(553.f - 136.f, 298.f, 136.f, 16.f), juce::Colour(0xFFCCFF00), juce::Colour(0xFF0A0A0A), 2.f, "ARRASTRA AL CHANNEL RACK", 9.f, juce::Colour(0xFF0A0A0A));
    const Rc well(263, 321, 290, 80);
    g.setColour(s.well);
    g.fillRoundedRectangle(well, 10.f);
    g.setColour(s.wellBorder);
    g.drawRoundedRectangle(well.reduced(1.5f), 8.5f, 3.f);
    // teclas
    const float ky = 328.f;
    const int kcol[6] = {0, 1, 0, 1, 0, 0};
    for (int i = 0; i < 6; ++i) {
        g.setColour(kcol[i] ? s.keyDark : s.keyLight);
        g.fillRect(Rc(270.f, ky + 11.f * i, 14.f, 11.f));
    }
    const auto roll = rRoll();
    const int steps = 16 * std::max(1, v.bars);
    for (int i = 0; i <= steps; i += 4) {
        const float x = roll.getX() + roll.getWidth() * (float)i / (float)steps;
        const bool bar = i % 16 == 0;
        g.setColour((proc.isDark() ? juce::Colour(0xFF0A0A0A) : juce::Colour(0xFFF1F1EC)).withAlpha(bar ? 0.45f : 0.22f));
        g.fillRect(x - 1.f, roll.getY(), 2.f, roll.getHeight());
    }
    if (!v.pattern.empty()) {
        int mn = 999, mx = -999;
        for (auto& n : v.pattern) { mn = std::min(mn, n.pitch); mx = std::max(mx, n.pitch); }
        const int t = proc.getType();
        const int drumRow[5] = {5, 3, 2, 0, 0};
        for (auto& n : v.pattern) {
            int row = drumRow[t];
            if (t == (int)SoundType::Bass) row = 4 - (int)std::lround((float)(n.pitch - mn) / (float)std::max(1, mx - mn) * 3.f);
            const float w = std::max(1, n.len) / (float)steps * roll.getWidth() - 1.5f;
            const Rc nr(roll.getX() + n.step / (float)steps * roll.getWidth(), roll.getY() + 11.f * (float)row, std::max(4.f, w), 11.f);
            g.setColour(s.noteBg.withAlpha(0.45f + 0.55f * (float)n.vel / 127.f));
            g.fillRoundedRectangle(nr, 3.f);
            g.setColour(juce::Colour(0xFF0A0A0A));
            g.drawRoundedRectangle(nr.reduced(0.5f), 2.5f, 1.f);
        }
    }
    // pastilla del MIDI arrastrable
    const auto mp = rMidiPill();
    g.setColour(juce::Colour(0xFFF1F1EC));
    g.fillRoundedRectangle(mp, 17.f);
    g.setColour(juce::Colour(0xFF0A0A0A));
    g.drawRoundedRectangle(mp.reduced(1.5f), 15.5f, 3.f);
    for (int i = 0; i < 6; ++i)
        g.fillEllipse(mp.getX() + 14.f + (float)(i % 2) * 8.f, mp.getY() + 10.f + (float)(i / 2) * 6.f, 3.f, 3.f);
    g.setFont(bodyFont(11.f));
    g.drawText(v.midiName.isEmpty() ? juce::String::fromUTF8("SIN PATRÓN TODAVÍA") : v.midiName, Rc(mp.getX() + 34.f, mp.getY(), mp.getWidth() - 140.f, mp.getHeight()), juce::Justification::centredLeft, true);
    pill(g, Rc(mp.getRight() - 96.f, mp.getY() + 8.f, 90.f, 18.f), juce::Colour(0xFFCCFF00), juce::Colour(0xFF0A0A0A), 2.f, "CHANNEL RACK", 10.f, juce::Colour(0xFF0A0A0A));
}

void GravityEditor::paintClone(juce::Graphics& g, const Skin& s, const GravityProcessor::View& v) {
    const auto r = rClone();
    const bool busy = v.status == GravityProcessor::Status::Cloning || v.status == GravityProcessor::Status::Analyzing;
    g.setColour(s.ink);
    g.fillRoundedRectangle(r.translated(5.f, 5.f), 16.f);
    g.setColour(juce::Colour(0xFFCCFF00));
    g.fillRoundedRectangle(r, 16.f);
    g.setColour(s.ink);
    g.drawRoundedRectangle(r.reduced(2.f), 14.f, 4.f);
    // estrella
    juce::Path star;
    const float cx = r.getCentreX(), cy = r.getY() + 52.f;
    star.startNewSubPath(cx, cy - 20.f);
    star.lineTo(cx + 4.8f, cy - 6.8f); star.lineTo(cx + 18.f, cy - 2.f); star.lineTo(cx + 4.8f, cy + 2.8f);
    star.lineTo(cx, cy + 20.f); star.lineTo(cx - 4.8f, cy + 2.8f); star.lineTo(cx - 18.f, cy - 2.f); star.lineTo(cx - 4.8f, cy - 6.8f);
    star.closeSubPath();
    g.setColour(juce::Colour(0xFFF1F1EC));
    g.fillPath(star);
    g.setColour(juce::Colour(0xFF0A0A0A));
    g.strokePath(star, juce::PathStrokeType(2.f, juce::PathStrokeType::mitered));
    const float maxW = r.getWidth() - 26.f;
    if (busy) {
        const juce::String label = juce::String((int)std::lround(v.progress * 100.f)) + "%";
        auto f = titleFont(30.f);
        const float tw = textWidth(f, label);
        strokedText(g, label, f, cx - tw / 2.f, r.getY() + 112.f, juce::Colour(0xFFF1F1EC), juce::Colour(0xFF0A0A0A), 5.f);
    } else {
        auto f = titleFont(22.f);
        const float w = std::max(textWidth(f, "EXTRAER"), textWidth(f, "DRUMS"));
        if (w > maxW) f = titleFont(22.f * maxW / w);
        const float t1 = textWidth(f, "EXTRAER"), t2 = textWidth(f, "DRUMS");
        strokedText(g, "EXTRAER", f, cx - t1 / 2.f, r.getY() + 100.f, juce::Colour(0xFFF1F1EC), juce::Colour(0xFF0A0A0A), 4.5f);
        strokedText(g, "DRUMS", f, cx - t2 / 2.f, r.getY() + 126.f, juce::Colour(0xFFF1F1EC), juce::Colour(0xFF0A0A0A), 4.5f);
    }
    if (busy) {
        g.setColour(juce::Colour(0xFF0A0A0A));
        g.setFont(bodyFont(10.f));
        g.drawText(v.status == GravityProcessor::Status::Cloning ? juce::String::fromUTF8("AISLANDO DRUMS · CLIC CANCELA") : juce::String::fromUTF8("ANALIZANDO · CLIC CANCELA"), Rc(r.getX() + 4.f, r.getBottom() - 30.f, r.getWidth() - 8.f, 14.f), juce::Justification::centred, false);
    }
}

void GravityEditor::paintFooter(juce::Graphics& g, const Skin& s, const GravityProcessor::View& v) {
    const Rc r(4, 473, 712, 33);
    g.setColour(s.footBg);
    g.fillRect(r);
    g.setColour(juce::Colour(0xFFCCFF00));
    g.fillRect(Rc(4, 473, 712, 3));
    juce::String t = juce::String::fromUTF8("SUELTA MP3 · FLAC · WAV SOBRE LA ONDA · LATENCIA 0 ms");
    using St = GravityProcessor::Status;
    if (v.status == St::Analyzing) t = juce::String::fromUTF8("ANALIZANDO LA CANCIÓN… ") + juce::String((int)std::lround(v.progress * 100.f)) + "%";
    else if (v.status == St::Cloning) t = (v.message.isNotEmpty() ? v.message.toUpperCase() : juce::String::fromUTF8("AISLANDO LOS DRUMS…")) + " " + juce::String((int)std::lround(v.progress * 100.f)) + "%";
    else if (v.status == St::Error || (v.message.isNotEmpty() && v.status != St::Idle)) t = v.message.toUpperCase();
    else if (v.status == St::Ready) t = juce::String::fromUTF8("LISTO · PULSA EXTRAER DRUMS");
    else if (v.status == St::Done) {
        auto two = [](int x) { return juce::String(x).paddedLeft('0', 2); };
        juce::String src = v.single ? juce::String("GOLPE REAL EN ") + two((int)(v.timeSec / 60)) + ":" + two((int)std::fmod(v.timeSec, 60.0)) : juce::String("PROMEDIO DE VARIOS GOLPES");
        t = src + juce::String::fromUTF8(" · ") + juce::String((int)std::lround(v.shotMs)) + juce::String::fromUTF8(" ms · ARRASTRA EL ONE-SHOT Y EL MIDI AL DAW");
    }
    g.setColour(s.footFg);
    g.setFont(bodyFont(12.f));
    g.drawText(t, Rc(18, 479, 420, 22), juce::Justification::centredLeft, true);
    const juce::String aiText = !v.aiAvailable ? juce::String::fromUTF8("SIN IA · CLÁSICO") : (v.aiActive ? juce::String::fromUTF8("IA: ACTIVADA") : juce::String::fromUTF8("IA: APAGADA"));
    pill(g, rAi(), v.aiAvailable && v.aiActive ? juce::Colour(0xFFCCFF00) : s.chipBg, juce::Colour(0xFF0A0A0A), 2.f, aiText, 11.f, v.aiAvailable && v.aiActive ? juce::Colour(0xFF0A0A0A) : s.chipFg);
    pill(g, rQuality(), juce::Colour(0xFFCCFF00), juce::Colour(0xFF0A0A0A), 2.f, proc.isQualityMax() ? "CALIDAD MAX" : juce::String::fromUTF8("CALIDAD RÁPIDA"), 12.f, juce::Colour(0xFF0A0A0A));
    g.setColour(s.footFg);
    g.drawLine(696.f, 497.f, 684.f + 14.f, 485.f, 2.5f);
    g.drawLine(696.f, 491.f, 690.f, 497.f, 2.5f);
}

// ------------------------------------------------------------------ interaccion
void GravityEditor::openChooser() {
    chooser = std::make_unique<juce::FileChooser>("Elige una cancion", juce::File(), "*.mp3;*.wav;*.flac;*.aif;*.aiff;*.ogg");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [this](const juce::FileChooser& fc) {
                             const auto f = fc.getResult();
                             if (f.existsAsFile()) proc.loadSong(f);
                         });
}

bool GravityEditor::isInterestedInFileDrag(const juce::StringArray& files) {
    for (auto& f : files) {
        const auto e = juce::File(f).getFileExtension().toLowerCase();
        if (e == ".mp3" || e == ".wav" || e == ".flac" || e == ".aif" || e == ".aiff" || e == ".ogg") return true;
    }
    return false;
}
void GravityEditor::filesDropped(const juce::StringArray& files, int, int) {
    for (auto& f : files)
        if (isInterestedInFileDrag(juce::StringArray(f))) { proc.loadSong(juce::File(f)); return; }
}

void GravityEditor::startEdit(int k) {
    editing = k;
    const auto r = rKnobValue(k).expanded(4.f, 1.f);
    editor.setBounds(juce::Rectangle<int>((int)(r.getX() * scale), (int)(r.getY() * scale), (int)(r.getWidth() * scale), (int)(r.getHeight() * scale)));
    editor.setFont(bodyFont(11.f * scale));
    editor.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xFFF1F1EC));
    editor.setColour(juce::TextEditor::textColourId, juce::Colour(0xFF0A0A0A));
    editor.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xFF0A0A0A));
    editor.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colour(0xFFCCFF00));
    juce::String txt = knobText(k);
    editor.setText(k >= 4 ? txt.removeCharacters(" %HzmsdBct+") : (k == 1 ? txt : (k == 3 ? txt.removeCharacters(" st") : txt.removeCharacters("%"))), false);
    editor.setVisible(true);
    editor.grabKeyboardFocus();
    editor.selectAll();
    repaint();
}
void GravityEditor::finishEdit(bool apply) {
    if (editing < 0) return;
    const int k = editing;
    editing = -1;
    const auto txt = editor.getText().trim().toUpperCase();
    editor.setVisible(false);
    if (apply && txt.isNotEmpty() && k >= 4) {
        const int j = k - 4;
        float v = txt.removeCharacters("LR").getFloatValue();
        if (kLow[j].pct) v /= 100.f;
        lowSet(prm, j, v);
        commitParams();
    } else if (apply && txt.isNotEmpty()) {
        if (k == 1) {
            float n = txt.removeCharacters("LR").getFloatValue();
            if (txt.startsWithChar('L') || txt.startsWithChar('-')) n = -std::abs(n);
            setKnob(1, 0.5f + juce::jlimit(-100.f, 100.f, n) / 200.f);
        } else if (k == 3) {
            prm.tune = juce::jlimit(-12.f, 12.f, txt.removeCharacters("ST ").getFloatValue());   // se aceptan decimales al escribir
        } else setKnob(k, juce::jlimit(0.f, 100.f, txt.getFloatValue()) / 100.f);
        commitParams();
    }
    repaint();
}

void GravityEditor::mouseDown(const juce::MouseEvent& e) {
    if (editing >= 0) finishEdit(true);
    const P pa(toDesign((float)e.x), toDesign((float)e.y));   // coordenadas absolutas
    const P p(pa.x, pa.y - kRowDy);                           // segunda fila y pie (coordenadas 'antiguas')
    downPos = e.getPosition();
    drag = Drag::None;
    exported = false;
    const auto v = proc.getView();

    if (rSkin().contains(pa)) { proc.setDark(!proc.isDark()); repaint(); return; }
    for (int i = 0; i < 4; ++i)
        if (rChip(i).contains(pa)) { proc.setType(i); repaint(); return; }
    if (rSongWell().contains(pa)) { openChooser(); return; }
    // franja AJUSTES
    if (rStrip().contains(pa)) {
        for (int i = 0; i < 4; ++i) {
            if (!knobText(i).isEmpty() && rKnobValue(i).contains(pa)) { startEdit(i); return; }
            if (rKnob(i).expanded(6.f).contains(pa)) { drag = Drag::Knob; dragIdx = i; dragY0 = (float)e.y; dragV0 = knobValue(i); return; }
        }
        return;
    }
    // fila LOW-END
    if (rLowRow().contains(pa)) {
        if (rLowPill(1).contains(pa)) { prm.low.phaseAuto = !prm.low.phaseAuto; commitParams(); return; }
        if (rLowPill(2).contains(pa)) { prm.low.boostOn = !prm.low.boostOn; commitParams(); return; }
        if (rLowPill(3).contains(pa)) { prm.low.drumMode = !prm.low.drumMode; commitParams(); return; }
        for (int i = 4; i < 13; ++i) {
            if (rKnobValue(i).contains(pa)) { startEdit(i); return; }
            if (rKnob(i).expanded(6.f).contains(pa)) { drag = Drag::Knob; dragIdx = i; dragY0 = (float)e.y; dragV0 = knobValue(i); return; }
        }
        return;
    }
    if (rQuality().contains(p)) { proc.setQualityMax(!proc.isQualityMax()); repaint(); return; }
    if (rAi().contains(p)) { if (v.aiAvailable) proc.setUseAi(!proc.getUseAi()); repaint(); return; }
    if (rClone().contains(p)) {
        using St = GravityProcessor::Status;
        if (v.status == St::Analyzing || v.status == St::Cloning) proc.cancelWork();
        else proc.startClone();
        return;
    }

    if (eqOpen) {
        for (int i = 0; i < 3; ++i)
            if (rEqBtn(i).contains(p)) {
                if (i == 0 && eq.size() < 8) { eq.push_back({0, 1000.f, 0.f, 1.f}); selBand = (int)eq.size() - 1; commitEq(); }
                else if (i == 1 && selBand >= 0 && selBand < (int)eq.size()) { eq.erase(eq.begin() + selBand); selBand = eq.empty() ? -1 : std::max(0, selBand - 1); commitEq(); }
                else if (i == 2) { eqOpen = false; repaint(); }
                return;
            }
        for (int i = 0; i < 6; ++i)
            if (rEqType(i).contains(p) && selBand >= 0 && selBand < (int)eq.size()) {
                auto& b = eq[(size_t)selBand];
                b.type = i;
                if (i >= 3) b.gainDb = 0.f;
                commitEq();
                return;
            }
        const auto cr = rEqCurve();
        if (cr.contains(p)) {
            const P q(p.x - cr.getX(), p.y - cr.getY());
            for (size_t i = 0; i < eq.size(); ++i) {
                const float nx = eqX(eq[i].freq), ny = eq[i].type >= 3 ? 57.f : eqY(eq[i].gainDb);
                if (std::hypot(q.x - nx, q.y - ny) < 10.f) { selBand = (int)i; drag = Drag::EqNode; dragIdx = (int)i; repaint(); return; }
            }
            if (eq.size() < 8) {
                eq.push_back({0, juce::jlimit(20.f, 20000.f, eqF(q.x)), juce::jlimit(-12.f, 12.f, (57.f - q.y) / 4.5f), 1.f});
                selBand = (int)eq.size() - 1;
                drag = Drag::EqNode;
                dragIdx = selBand;
                commitEq();
            }
        }
        return;
    }

    // tarjeta del one-shot
    if (rPlay().contains(p)) { proc.triggerPreview(!v.playing); return; }
    if (v.candCount > 1 && rCand().contains(p)) { proc.selectCandidate(v.candIdx + (p.x < rCand().getCentreX() ? -1 : 1)); return; }
    if (v.hasShot && rClean().contains(p)) { prm.synth = prm.synth < 0.5f ? 1.f : 0.f; commitParams(); return; }
    if (rEqPill().contains(p)) { eqOpen = true; repaint(); return; }
    const auto in = rShotInner();
    const float fiX = in.getX() + prm.fadeIn * 180.f, foX = in.getX() + (1.f - prm.fadeOut) * 180.f;
    if (std::hypot(p.x - fiX, p.y - (in.getY() + 6.f)) < 9.f) { drag = Drag::FadeIn; return; }
    if (std::hypot(p.x - foX, p.y - (in.getY() + 6.f)) < 9.f) { drag = Drag::FadeOut; return; }
    if (rShotWell().contains(p) && v.hasShot) { drag = Drag::ExportWav; return; }
    if (rMidiPill().contains(p) && v.hasShot) { drag = Drag::ExportMidi; return; }
    if (rRoll().expanded(8.f).contains(p) && v.hasShot) { drag = Drag::ExportMidi; return; }
}

void GravityEditor::mouseDrag(const juce::MouseEvent& e) {
    const P p(toDesign((float)e.x), toDesign((float)e.y) - kRowDy);
    switch (drag) {
        case Drag::Knob: {
            const float fine = e.mods.isShiftDown() ? 0.25f : 1.f;
            setKnob(dragIdx, dragV0 + (dragY0 - (float)e.y) / (150.f * scale) * fine);
            if (dragIdx == 1 && std::abs(prm.pan - 0.5f) < 0.015f) prm.pan = 0.5f;
            commitParams();
            break;
        }
        case Drag::FadeIn: {
            const auto in = rShotInner();
            prm.fadeIn = juce::jlimit(0.f, std::min(0.5f, 1.f - prm.fadeOut - 0.02f), (p.x - in.getX()) / 180.f);
            commitParams();
            break;
        }
        case Drag::FadeOut: {
            const auto in = rShotInner();
            prm.fadeOut = juce::jlimit(0.f, 1.f - prm.fadeIn - 0.02f, 1.f - (p.x - in.getX()) / 180.f);
            commitParams();
            break;
        }
        case Drag::EqNode: {
            if (dragIdx < 0 || dragIdx >= (int)eq.size()) break;
            const auto cr = rEqCurve();
            auto& b = eq[(size_t)dragIdx];
            b.freq = juce::jlimit(20.f, 20000.f, eqF(p.x - cr.getX()));
            if (b.type < 3) b.gainDb = juce::jlimit(-12.f, 12.f, (57.f - (p.y - cr.getY())) / 4.5f);
            commitEq();
            break;
        }
        case Drag::ExportWav:
        case Drag::ExportMidi: {
            if (exported || e.getPosition().getDistanceFrom(downPos) < 8) break;
            exported = true;
            const auto f = drag == Drag::ExportWav ? proc.getWavFile() : proc.getMidiFile();
            if (f.existsAsFile())
                juce::DragAndDropContainer::performExternalDragDropOfFiles(juce::StringArray(f.getFullPathName()), false, this);
            break;
        }
        default: break;
    }
}

void GravityEditor::mouseUp(const juce::MouseEvent&) {
    if (drag == Drag::ExportWav && !exported) proc.triggerPreview(true);   // clic en la onda: suena el one-shot
    drag = Drag::None;
    dragIdx = -1;
}

void GravityEditor::mouseDoubleClick(const juce::MouseEvent& e) {
    const P pa(toDesign((float)e.x), toDesign((float)e.y));
    const P p(pa.x, pa.y - kRowDy);
    for (int i = 0; i < 4; ++i)
        if (rChip(i).contains(pa)) { proc.setType(i); proc.triggerPreview(true); return; }   // doble clic: selecciona y suena el one-shot
    for (int i = 0; i < 13; ++i)
        if (rKnob(i).expanded(6.f).contains(pa)) { resetKnob(i); return; }
    if (eqOpen) return;
    const auto in = rShotInner();
    if (std::abs(p.x - (in.getX() + prm.fadeIn * 180.f)) < 12.f && std::abs(p.y - in.getY()) < 14.f) { prm.fadeIn = 0.f; commitParams(); }
    else if (std::abs(p.x - (in.getX() + (1.f - prm.fadeOut) * 180.f)) < 12.f && std::abs(p.y - in.getY()) < 14.f) { prm.fadeOut = 0.12f; commitParams(); }
}

void GravityEditor::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) {
    if (!eqOpen || selBand < 0 || selBand >= (int)eq.size()) return;
    const P p(toDesign((float)e.x), toDesign((float)e.y) - kRowDy);
    if (!rEqCurve().contains(p)) return;
    auto& b = eq[(size_t)selBand];
    b.q = juce::jlimit(0.2f, 12.f, b.q * std::pow(1.15f, w.deltaY * 4.f));
    commitEq();
}
