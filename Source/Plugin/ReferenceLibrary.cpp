#include "ReferenceLibrary.h"

namespace mi
{
namespace
{
    juce::AudioBuffer<float> resample (const juce::AudioBuffer<float>& src, double srcRate, double dstRate)
    {
        if (std::abs (srcRate - dstRate) < 0.5)
            return src;

        const double ratio = srcRate / dstRate;
        const int outLen = std::max (0, (int) ((double) src.getNumSamples() / ratio) - 64);
        juce::AudioBuffer<float> out (2, outLen);
        for (int ch = 0; ch < 2; ++ch)
        {
            juce::WindowedSincInterpolator interp;
            interp.process (ratio, src.getReadPointer (ch), out.getWritePointer (ch), outLen);
        }
        return out;
    }
}

ReferenceLibrary::ReferenceLibrary()
{
    formatManager.registerBasicFormats();
    for (auto& c : cancelFlags) c = std::make_shared<std::atomic<bool>> (false);
}

ReferenceLibrary::~ReferenceLibrary()
{
    for (auto& c : cancelFlags) c->store (true);
    pool.removeAllJobs (true, 10000);
}

void ReferenceLibrary::setHostRate (double fs)
{
    std::array<juce::File, kSlots> toReload;
    {
        std::lock_guard<std::mutex> g (lock);
        if (std::abs (fs - hostRate) < 0.5) return;
        hostRate = fs;
        for (int i = 0; i < kSlots; ++i)
            if (files[(size_t) i] != juce::File()) toReload[(size_t) i] = files[(size_t) i];
    }
    for (int i = 0; i < kSlots; ++i)
        if (toReload[(size_t) i] != juce::File())
            startJob (i, toReload[(size_t) i], fs);
}

void ReferenceLibrary::load (int slot, const juce::File& file)
{
    if (slot < 0 || slot >= kSlots) return;
    double rate;
    {
        std::lock_guard<std::mutex> g (lock);
        files[(size_t) slot] = file;
        rate = hostRate > 0 ? hostRate : 48000.0;
    }
    startJob (slot, file, rate);
}

void ReferenceLibrary::clear (int slot)
{
    if (slot < 0 || slot >= kSlots) return;
    {
        std::lock_guard<std::mutex> g (lock);
        cancelFlags[(size_t) slot]->store (true);
        ++generation[(size_t) slot];
        tracks[(size_t) slot].reset();
        files[(size_t) slot] = juce::File();
        status[(size_t) slot] = {};
    }
    sendChangeMessage();
}

std::shared_ptr<const ReferenceTrack> ReferenceLibrary::get (int slot) const
{
    std::lock_guard<std::mutex> g (lock);
    return (slot >= 0 && slot < kSlots) ? tracks[(size_t) slot] : nullptr;
}

SlotStatus ReferenceLibrary::getStatus (int slot) const
{
    std::lock_guard<std::mutex> g (lock);
    return (slot >= 0 && slot < kSlots) ? status[(size_t) slot] : SlotStatus {};
}

juce::String ReferenceLibrary::getPath (int slot) const
{
    std::lock_guard<std::mutex> g (lock);
    return (slot >= 0 && slot < kSlots) ? files[(size_t) slot].getFullPathName() : juce::String();
}

void ReferenceLibrary::startJob (int slot, const juce::File& file, double rate)
{
    int gen;
    std::shared_ptr<std::atomic<bool>> cancel;
    std::shared_ptr<const ReferenceTrack> prior;
    {
        std::lock_guard<std::mutex> g (lock);
        cancelFlags[(size_t) slot]->store (true);
        cancelFlags[(size_t) slot] = std::make_shared<std::atomic<bool>> (false);
        cancel = cancelFlags[(size_t) slot];
        gen = ++generation[(size_t) slot];
        prior = tracks[(size_t) slot];
        if (! (prior && prior->file == file)) prior.reset();
        status[(size_t) slot] = { SlotStatus::Loading, 0.0f, file.getFileNameWithoutExtension(), "Cargando..." };
    }
    sendChangeMessage();

    pool.addJob ([this, slot, file, rate, gen, cancel, prior]
    {
        auto setStatus = [&] (SlotStatus s)
        {
            std::lock_guard<std::mutex> g (lock);
            if (generation[(size_t) slot] == gen) status[(size_t) slot] = s;
        };
        auto fail = [&] (const juce::String& msg)
        {
            setStatus ({ SlotStatus::Error, 0.0f, file.getFileNameWithoutExtension(), msg });
            sendChangeMessage();
        };

        std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
        if (reader == nullptr) { fail ("Formato no soportado"); return; }
        if (reader->sampleRate <= 0 || reader->lengthInSamples <= 0) { fail ("Archivo vacío"); return; }

        const auto maxLen = (juce::int64) (kMaxSeconds * reader->sampleRate);
        const int len = (int) std::min (reader->lengthInSamples, maxLen);
        juce::AudioBuffer<float> src (2, len);
        src.clear();

        // Lectura por bloques para poder informar del progreso y cancelar
        const int chunk = 1 << 18;
        for (int pos = 0; pos < len; pos += chunk)
        {
            if (cancel->load()) return;
            const int n = std::min (chunk, len - pos);
            reader->read (&src, pos, n, pos, true, true);
            setStatus ({ SlotStatus::Loading, 0.2f * (float) pos / (float) len, file.getFileNameWithoutExtension(), "Decodificando..." });
        }
        if (reader->numChannels == 1)
            src.copyFrom (1, 0, src, 0, 0, len);

        auto track = std::make_shared<ReferenceTrack>();
        track->file = file;
        track->name = file.getFileNameWithoutExtension();
        track->sourceRate = reader->sampleRate;
        track->lengthSec = (double) len / reader->sampleRate;

        if (prior)
        {
            track->analysis = prior->analysis;   // solo cambia la frecuencia del host
        }
        else
        {
            sendChangeMessage();
            track->analysis = analyseOffline (src.getReadPointer (0), src.getReadPointer (1), len, reader->sampleRate,
                                              4.0f, 16.0,
                                              [&] (float p) { setStatus ({ SlotStatus::Loading, 0.2f + 0.7f * p, track->name, "Analizando..." }); },
                                              cancel.get());
            if (cancel->load()) return;
            if (! track->analysis.ok) { fail ("Sin audio analizable"); return; }
        }

        setStatus ({ SlotStatus::Loading, 0.95f, track->name, "Preparando reproducción..." });
        track->play = resample (src, reader->sampleRate, rate);
        track->playRate = rate;
        track->dropStart = (juce::int64) (track->analysis.dropStartSec * rate);
        track->dropEnd   = std::min ((juce::int64) (track->analysis.dropEndSec * rate), (juce::int64) track->play.getNumSamples());
        if (track->dropEnd <= track->dropStart) { track->dropStart = 0; track->dropEnd = track->play.getNumSamples(); }

        if (cancel->load()) return;
        {
            std::lock_guard<std::mutex> g (lock);
            if (generation[(size_t) slot] != gen) return;
            tracks[(size_t) slot] = track;
            status[(size_t) slot] = { SlotStatus::Ready, 1.0f, track->name, juce::String (track->lengthSec / 60.0, 1) + " min" };
        }
        sendChangeMessage();
    });
}
} // namespace mi
