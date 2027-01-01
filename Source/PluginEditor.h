#pragma once
#include "PluginProcessor.h"

namespace palette {
const juce::Colour bg { 0xff171a30 }, panel { 0xff22264a }, line { 0xff3a4070 }, text { 0xffeceefc },
                   dim { 0xff9aa0cc }, original { 0xff8289bd }, snapped { 0xff5ee6c5 },
                   early { 0xffffc15e }, late { 0xffff6f91 };
}

class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
};

// Due corsie (originale e quantizzata) unite da fili che mostrano lo spostamento di ogni snap point.
class TimelineView : public juce::Component
{
public:
    explicit TimelineView (QuantaudioProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    void clampView();
    // >0: indice snap point +1; <0: segmento (indice +1 negato); 0: nessuno
    int handleAt (const juce::MouseEvent&);
    double sampleToX (double s) const { return (s / total - viewStart) / viewSize * getWidth(); }
    double xToSample (double x) const { return (viewStart + x / getWidth() * viewSize) * total; }
    QuantaudioProcessor& proc;
    double viewStart = 0.0, viewSize = 1.0, dragStart = 0.0, total = 1.0;

    enum class Drag { none, point, segment };
    Drag drag = Drag::none;
    int dragIndex = -1;
    double dragX = 0.0;
    long dragPointFrom = 0, dragGhostSample = 0, dragSegKey = 0, dragSegDelta = 0;
};

class DragHandle : public juce::Component
{
public:
    explicit DragHandle (QuantaudioProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { dragging = false; }
    void mouseDrag (const juce::MouseEvent&) override;

private:
    QuantaudioProcessor& proc;
    bool dragging = false;
};

class QuantaudioEditor : public juce::AudioProcessorEditor,
                         public juce::FileDragAndDropTarget,
                         public juce::DragAndDropContainer,
                         private juce::Timer
{
public:
    explicit QuantaudioEditor (QuantaudioProcessor&);
    ~QuantaudioEditor() override { setLookAndFeel (nullptr); }
    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return ! pluginMode; }
    void filesDropped (const juce::StringArray& f, int, int) override { proc.loadFile (juce::File (f[0])); }

private:
    void timerCallback() override;
    void chooseFile (bool save);

    QuantaudioProcessor& proc;
    bool pluginMode = false;
    Look look;
    TimelineView timeline;
    DragHandle drag;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::TextButton load { "Carica file" }, play { "Anteprima" },
                     save { "Esporta WAV" }, detect { "Deduci BPM dalla traccia" },
                     analyze { "Analizza" }, quantize { "Quantizza" };
    juce::ToggleButton sync { "Usa i BPM della DAW" }, fill { "Riempi i vuoti" }, listen { "Ascolta quantizzato" },
                     apply { "Applica" };
    juce::Slider bpm, strength, sensitivity, shift, xfade;
    juce::ComboBox grid, mode;
    juce::Label labels[7];

    using APVTS = juce::AudioProcessorValueTreeState;
    std::vector<std::unique_ptr<APVTS::SliderAttachment>> sliders;
    std::vector<std::unique_ptr<APVTS::ButtonAttachment>> buttons;
    std::vector<std::unique_ptr<APVTS::ComboBoxAttachment>> combos;
};
