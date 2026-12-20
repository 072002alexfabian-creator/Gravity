// Gravity - interfaz (JUCE 8). Un solo componente dibujado a mano en coordenadas de diseno 720 x 690
// y escalado al tamano de la ventana (redimensionable con proporcion fija). Tamano de diseno: 720 x 690.
#pragma once
#include "PluginProcessor.h"

class GravityEditor : public juce::AudioProcessorEditor,
                      public juce::FileDragAndDropTarget,
                      private juce::Timer {
public:
    explicit GravityEditor(GravityProcessor&);
    ~GravityEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int, int) override;

private:
    using P = juce::Point<float>;
    using Rc = juce::Rectangle<float>;
    struct Skin {
        juce::Colour bg, card, ink, well, wellBorder, waveRest, waveHit, chipBg, chipFg, escBg, escLabel, escVal, footBg, footFg,
            keyLight, keyDark, noteBg, logoA, logoB, skinBg, skinFg, fadeFill, fadeLine, eqGrid, eqZero, eqLabel, nodeBg, text;
    };
    enum class Drag { None, Knob, FadeIn, FadeOut, EqNode, ExportWav, ExportMidi };

    Skin makeSkin() const;
    juce::Font titleFont(float h) const;
    juce::Font bodyFont(float h) const;
    static float textWidth(const juce::Font&, const juce::String&);
    void card(juce::Graphics&, Rc r, const Skin&, float shadow = 4.f);
    void pill(juce::Graphics&, Rc r, juce::Colour fill, juce::Colour border, float bw, const juce::String& text, float fontH, juce::Colour textCol);
    void strokedText(juce::Graphics&, const juce::String& t, juce::Font f, float x, float baseline, juce::Colour fill, juce::Colour stroke, float sw);

    void paintHeader(juce::Graphics&, const Skin&);
    void paintSong(juce::Graphics&, const Skin&, const GravityProcessor::View&);
    void paintTypes(juce::Graphics&, const Skin&, const GravityProcessor::View&);
    void paintAdjust(juce::Graphics&, const Skin&);
    void paintLowEnd(juce::Graphics&, const Skin&);
    void paintShot(juce::Graphics&, const Skin&, const GravityProcessor::View&);
    void paintEq(juce::Graphics&, const Skin&);
    void paintPattern(juce::Graphics&, const Skin&, const GravityProcessor::View&);
    void paintClone(juce::Graphics&, const Skin&, const GravityProcessor::View&);
    void paintFooter(juce::Graphics&, const Skin&, const GravityProcessor::View&);

    // geometria (coordenadas de diseno)
    static Rc rSkin() { return {596, 19, 104, 30}; }
    static Rc rSongCard() { return {18, 78, 330, 190}; }
    static Rc rSongWell() { return {33, 123, 300, 76}; }
    static Rc rTypesCard() { return {360, 78, 342, 190}; }
    static Rc rChip(int i);
    static Rc rShotCard() { return {18, 284, 220, 170}; }
    // las filas 2 y el pie usan coordenadas 'antiguas' y se dibujan desplazadas 68 px hacia abajo
    static Rc rShotWell() { return {31, 319, 194, 122}; }
    static Rc rShotInner() { return {38, 326, 180, 108}; }
    static Rc rPlay() { return {98, 297, 18, 18}; }
    static Rc rCand() { return {120, 298, 54, 16}; }
    static Rc rClean() { return {41, 416, 44, 15}; }
    static Rc rEqPill();
    static Rc rAi() { return {448, 479, 110, 22}; }
    static Rc rKnob(int i);          // franja AJUSTES (i 0..3) y fila LOW-END (i 4..12), coordenadas absolutas
    static Rc rLowRow() { return {18, 352, 684, 96}; }
    static Rc rLowCard(int c);       // 0 SUB LAYER, 1 40 HZ, 2 CLIPPER
    static Rc rLowPill(int t);       // 0 SENO (solo muestra), 1 FASE AUTO, 2 BOOST, 3 DRUMS
    void resetKnob(int i);
    Rc rKnobValue(int i) const;
    static Rc rPatCard() { return {250, 284, 316, 170}; }
    static Rc rRoll() { return {270, 328, 275, 66}; }
    static Rc rMidiPill() { return {263, 405, 290, 34}; }
    static Rc rClone() { return {578, 284, 124, 170}; }
    static Rc rStrip() { return {18, 284, 684, 52}; }
    static Rc rQuality() { return {566, 479, 108, 22}; }
    // EQ
    static Rc rEqCurve() { return {64, 322, 158, 114}; }
    static Rc rEqType(int i) { return {31, 319.f + 20.f * i, 24, 17}; }
    static Rc rEqBtn(int i) { return {163.f + 22.f * i, 297, 18, 18}; }  // 0 +, 1 -, 2 x
    float eqX(float f) const;
    float eqF(float x) const;
    static float eqY(float g) { return 57.f - g * 4.5f; }

    void commitParams();
    void commitEq();
    void startEdit(int knob);
    void finishEdit(bool apply);
    juce::String knobText(int i) const;
    float knobValue(int i) const;
    void setKnob(int i, float v);
    float toDesign(float v) const { return v / scale; }
    void openChooser();
    bool getTypeIsBass() const;

    GravityProcessor& proc;
    GravityProcessor::Params prm;
    std::vector<gravity::EqBand> eq;
    int selBand = 0;
    bool eqOpen = false;
    float scale = 1.f;
    Drag drag = Drag::None;
    int dragIdx = -1;
    float dragY0 = 0, dragV0 = 0;
    juce::Point<int> downPos;
    bool exported = false;
    int editing = -1;
    juce::TextEditor editor;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Typeface::Ptr titleFace, bodyFace;
    void timerCallback() override;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GravityEditor)
};
