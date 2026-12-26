#pragma once
// Analiza la mezcla en un hilo de fondo. El hilo de audio solo copia muestras
// a un FIFO sin bloqueo: el coste en el hilo de audio es prácticamente nulo.
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include "../Core/Analyzer.h"

namespace mi
{
class MixAnalysisEngine : private juce::Thread
{
public:
    MixAnalysisEngine();
    ~MixAnalysisEngine() override;

    void prepare (double sampleRate);
    void release();

    /** Hilo de audio. Si el FIFO está lleno se descartan muestras (nunca bloquea). */
    void push (const float* left, const float* right, int numSamples) noexcept;

    void requestReset() noexcept                 { resetRequested = true; }
    void setFocus (FocusMode f) noexcept         { focus = (int) f; }
    void setPaused (bool p) noexcept             { paused = p; }

    std::shared_ptr<const AnalysisSnapshot> getSnapshot() const;

private:
    void run() override;

    juce::AbstractFifo fifo { 1 << 17 };
    juce::AudioBuffer<float> fifoBuffer { 2, 1 << 17 };
    std::vector<float> workL, workR;

    std::mutex analyzerLock;
    Analyzer analyzer;
    double fs = 0.0;

    mutable std::mutex snapLock;
    std::shared_ptr<const AnalysisSnapshot> snapshot;

    std::atomic<bool> resetRequested { false }, paused { false }, prepared { false };
    std::atomic<int> focus { (int) FocusMode::Drops };
};
} // namespace mi
