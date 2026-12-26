#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "MixAnalysisEngine.h"
#include "ReferenceLibrary.h"
#include "LocalAIClient.h"
#include "../Core/CorrectionProcessor.h"
#include "../Core/ExplanationBuilder.h"

/** Estado de análisis listo para pintar (inmutable, compartido con el editor). */
struct MIViewState
{
    std::shared_ptr<const mi::AnalysisSnapshot> mix, ref;
    std::shared_ptr<const mi::ReferenceTrack> refTrack;
    mi::ComparisonResult cmp;
    mi::RecommendationResult recs;
    mi::CorrectionSettings current;
    int genre = 0;
    mi::FocusMode focus = mi::FocusMode::Drops;
    float refGainDb = 0;
};

class MixIntelligenceProcessor : public juce::AudioProcessor,
                                 private juce::Timer,
                                 private juce::ChangeListener
{
public:
    MixIntelligenceProcessor();
    ~MixIntelligenceProcessor() override;

    // AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "MIX INTELLIGENCE"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // API para el editor
    juce::AudioProcessorValueTreeState apvts;
    mi::ReferenceLibrary& getLibrary() { return library; }

    std::shared_ptr<const MIViewState> getView() const;
    mi::PointComparison inspect (float freqHz, float octaves = 1.0f / 3.0f) const;

    int  getActiveSlot() const { return activeSlot.load(); }
    void setActiveSlot (int slot);
    void loadReference (int slot, const juce::File& f);
    void clearReference (int slot);

    void applyRecommendations (const std::vector<int>& ids);   // vacío = todas las aplicables
    void undoCorrection();
    void resetCorrection();
    bool canUndo() const { return ! undoStack.empty(); }
    void resetMixAnalysis() { mixEngine.requestReset(); }

    double getRefPositionSec() const;
    void   jumpToDrop();

    mi::LocalAISettings aiSettings;
    mi::LocalAIClient aiClient;

    juce::String buildReport() const;
    juce::String buildAIPrompt (const juce::String& question) const;

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void refreshActiveTrack();
    void renderReference (float* outL, float* outR, int numSamples, bool hostPlaying, juce::int64 hostPos);

    mi::params::CorrectionParamRefs corrRefs;
    std::atomic<float>* pMonitor = nullptr;
    std::atomic<float>* pLevelMatch = nullptr;
    std::atomic<float>* pFocus = nullptr;
    std::atomic<float>* pPlayMode = nullptr;
    std::atomic<float>* pCorrEnabled = nullptr;
    std::atomic<float>* pCorrAmount = nullptr;
    std::atomic<float>* pGenre = nullptr;

    mi::CorrectionProcessor correction;
    mi::MixAnalysisEngine mixEngine;
    mi::ReferenceLibrary library;

    // Referencia activa (acceso desde audio bajo SpinLock; nunca se destruye en el hilo de audio)
    juce::SpinLock refLock;
    std::shared_ptr<const mi::ReferenceTrack> activeTrack;
    std::atomic<int> activeSlot { 0 };
    double refReadPos = 0.0;
    std::atomic<double> refPosSecAtomic { 0.0 };
    std::atomic<bool> jumpToDropRequested { false };
    int lastPlayMode = -1;

    juce::AudioBuffer<float> refBuffer;
    juce::LinearSmoothedValue<float> mixFade, refFade, refGainSmoothed;
    std::atomic<float> refGainDb { 0.0f };
    double currentRate = 48000.0;

    mutable std::mutex viewLock;
    std::shared_ptr<const MIViewState> view;

    std::vector<mi::CorrectionSettings> undoStack;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixIntelligenceProcessor)
};
