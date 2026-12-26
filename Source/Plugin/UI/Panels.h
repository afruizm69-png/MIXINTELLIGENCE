#pragma once
#include <set>
#include "MILookAndFeel.h"
#include "../PluginProcessor.h"

namespace mi::ui
{
// ---------------------------------------------------------------------------- Espectro
class SpectrumPanel : public Panel
{
public:
    explicit SpectrumPanel (MixIntelligenceProcessor& p);
    void setView (std::shared_ptr<const MIViewState> v);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent& e) override { mouseDown (e); }

private:
    float xToFreq (float x) const;
    float freqToX (float f) const;
    juce::Rectangle<float> specArea, diffArea;

    MixIntelligenceProcessor& proc;
    std::shared_ptr<const MIViewState> view;
    juce::TextButton totalBtn { "TOTAL" }, midBtn { "MID" }, sideBtn { "SIDE" };
    int mode = 0;                 // 0 total, 1 mid, 2 side
    float hoverFreq = -1.0f;
    float inspectFreq = 500.0f;
    PointComparison inspected;
};

// ---------------------------------------------------------------------------- Estéreo
class StereoPanel : public Panel
{
public:
    StereoPanel() : Panel (U ("ESTÉREO  ·  ANCHURA  ·  FASE")) {}
    void setView (std::shared_ptr<const MIViewState> v) { view = std::move (v); repaint(); }
    void paint (juce::Graphics&) override;
private:
    std::shared_ptr<const MIViewState> view;
};

// ---------------------------------------------------------------------------- Dinámica
class DynamicsPanel : public Panel
{
public:
    explicit DynamicsPanel (MixIntelligenceProcessor& p) : Panel (U ("SONORIDAD  ·  DINÁMICA")), proc (p) {}
    void setView (std::shared_ptr<const MIViewState> v) { view = std::move (v); repaint(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    MixIntelligenceProcessor& proc;
    std::shared_ptr<const MIViewState> view;
    juce::Rectangle<float> timelineArea;
};

// ---------------------------------------------------------------------------- Recomendaciones
class RecommendationsPanel : public Panel, private juce::ListBoxModel
{
public:
    explicit RecommendationsPanel (MixIntelligenceProcessor& p);
    void setView (std::shared_ptr<const MIViewState> v);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void selectedRowsChanged (int row) override;

    static std::string keyOf (const Recommendation& r) { return std::to_string ((int) r.type) + ":" + std::to_string (r.band); }
    std::vector<int> checkedIds() const;
    void showDetail();
    void askAI();
    void showAISettings();

    MixIntelligenceProcessor& proc;
    std::shared_ptr<const MIViewState> view;
    std::vector<Recommendation> items;
    std::set<std::string> unchecked;
    std::string selectedKey;
    bool showingFreeText = false;

    juce::ListBox list;
    juce::TextEditor detail;
    juce::TextButton applyMarked { "Aplicar marcadas" }, applyAll { "Aplicar todo" }, undo { "Deshacer" },
                     resetEq { U ("Reset corrección") }, report { "Informe" }, askAi { "Explicar con IA local" }, aiSettings { "IA..." };
};

// ---------------------------------------------------------------------------- Corrección
class CorrectionPanel : public Panel
{
public:
    explicit CorrectionPanel (MixIntelligenceProcessor& p);
    void setView (std::shared_ptr<const MIViewState> v);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;

    MixIntelligenceProcessor& proc;
    std::shared_ptr<const MIViewState> view;
    std::array<juce::Slider, kNumBands> mid, side;
    std::array<std::unique_ptr<SA>, kNumBands> midAtt, sideAtt;
    juce::Slider monoHz, balance, outGain, amount;
    std::unique_ptr<SA> monoHzAtt, balanceAtt, outAtt, amountAtt;
    juce::ToggleButton monoOn { "Bass Mono" }, enabled { U ("Corrección ON") };
    std::unique_ptr<BA> monoAtt, enabledAtt;
    juce::Rectangle<int> bandsArea;
};
} // namespace mi::ui
