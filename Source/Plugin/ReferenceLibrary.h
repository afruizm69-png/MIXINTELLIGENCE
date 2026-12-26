#pragma once
// Biblioteca de referencias: hasta 8 slots. Decodifica, analiza (offline, en
// segundo plano) y remuestrea a la frecuencia del host. Los objetos ReferenceTrack
// son inmutables una vez publicados => acceso seguro desde el hilo de audio.
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include "../Core/OfflineAnalysis.h"

namespace mi
{
struct ReferenceTrack
{
    juce::File file;
    juce::String name;
    double sourceRate = 0;
    double lengthSec = 0;
    OfflineResult analysis;

    juce::AudioBuffer<float> play;      // remuestreado a playRate
    double playRate = 0;
    juce::int64 dropStart = 0, dropEnd = 0;  // en muestras de 'play'

    const AnalysisSnapshot& snapshot (FocusMode f) const
    {
        return (f == FocusMode::Drops && analysis.drops.valid) ? analysis.drops : analysis.full;
    }
};

struct SlotStatus
{
    enum State { Empty, Loading, Ready, Error };
    State state = Empty;
    float progress = 0;
    juce::String name, message;
};

class ReferenceLibrary : public juce::ChangeBroadcaster
{
public:
    static constexpr int kSlots = 8;
    static constexpr double kMaxSeconds = 15.0 * 60.0;

    ReferenceLibrary();
    ~ReferenceLibrary() override;

    void setHostRate (double fs);
    void load (int slot, const juce::File& file);
    void clear (int slot);

    std::shared_ptr<const ReferenceTrack> get (int slot) const;
    SlotStatus getStatus (int slot) const;
    juce::String getPath (int slot) const;

    juce::AudioFormatManager& formats() { return formatManager; }
    juce::String wildcard() const { return formatManager.getWildcardForAllFormats(); }

private:
    void startJob (int slot, const juce::File& file, double rate);

    juce::AudioFormatManager formatManager;
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("MI Reference Loader").withNumberOfThreads (2) };

    mutable std::mutex lock;
    std::array<std::shared_ptr<const ReferenceTrack>, kSlots> tracks;
    std::array<SlotStatus, kSlots> status;
    std::array<juce::File, kSlots> files;
    std::array<int, kSlots> generation {};
    std::array<std::shared_ptr<std::atomic<bool>>, kSlots> cancelFlags;
    double hostRate = 0;
};
} // namespace mi
