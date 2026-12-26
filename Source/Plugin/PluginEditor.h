#pragma once
#include "PluginProcessor.h"
#include "UI/Panels.h"

class MixIntelligenceEditor : public juce::AudioProcessorEditor,
                              public juce::FileDragAndDropTarget,
                              private juce::Timer
{
public:
    explicit MixIntelligenceEditor (MixIntelligenceProcessor&);
    ~MixIntelligenceEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override;

private:
    void timerCallback() override;
    void chooseFile (int slot);
    void slotMenu (int slot);
    int  firstFreeSlot() const;
    void setMonitor (bool ref);

    static constexpr int kHeaderH = 108;
    MixIntelligenceProcessor& proc;
    mi::ui::MILookAndFeel lnf;

    juce::TextButton mixBtn { mi::ui::U ("A  ·  MEZCLA") }, refBtn { mi::ui::U ("B  ·  REFERENCIA") };
    std::array<juce::TextButton, mi::ReferenceLibrary::kSlots> slotBtns;
    juce::TextButton loadBtn { "Cargar..." }, dropBtn { "Ir al drop" }, resetBtn { "Reiniciar medida" };
    juce::ToggleButton levelMatch { "Level Match" };
    juce::ComboBox genreBox, focusBox, playBox;
    juce::Label genreLbl, focusLbl, playLbl;

    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<CA> genreAtt, focusAtt, playAtt;
    std::unique_ptr<BA> lmAtt;

    mi::ui::SpectrumPanel spectrum;
    mi::ui::StereoPanel stereo;
    mi::ui::DynamicsPanel dynamics;
    mi::ui::RecommendationsPanel recs;
    mi::ui::CorrectionPanel correction;

    std::unique_ptr<juce::FileChooser> chooser;
    juce::String statusText;
    bool dragHover = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixIntelligenceEditor)
};
