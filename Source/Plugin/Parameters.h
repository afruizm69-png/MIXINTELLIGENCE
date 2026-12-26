#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Core/RecommendationEngine.h"
#include "../Core/GenreProfiles.h"

namespace mi::params
{
inline const juce::String monitor      = "monitor";       // 0 = Mezcla, 1 = Referencia
inline const juce::String levelMatch   = "levelMatch";
inline const juce::String genre        = "genre";
inline const juce::String focus        = "focus";
inline const juce::String playMode     = "playMode";      // 0 libre, 1 bucle drop, 2 sync host
inline const juce::String corrEnabled  = "corrEnabled";
inline const juce::String corrAmount   = "corrAmount";
inline const juce::String bassMono     = "bassMono";
inline const juce::String bassMonoHz   = "bassMonoHz";
inline const juce::String balance      = "balance";
inline const juce::String outGain      = "outGain";
inline juce::String midGain (int band)  { return "mid" + juce::String (band); }
inline juce::String sideGain (int band) { return "side" + juce::String (band); }

inline juce::StringArray genreNames()
{
    juce::StringArray s;
    for (int g = 0; g < (int) Genre::NumGenres; ++g) s.add (genreName ((Genre) g));
    return s;
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto dbAttr = AudioParameterFloatAttributes().withLabel ("dB");

    l.add (std::make_unique<AudioParameterChoice> (ParameterID { monitor, 1 }, "Monitor", StringArray { "Mezcla", "Referencia" }, 0));
    l.add (std::make_unique<AudioParameterBool>   (ParameterID { levelMatch, 1 }, "Level Match", true));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { genre, 1 }, "Genero", genreNames(), 1));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { focus, 1 }, "Foco", StringArray { "Cancion completa", "Solo drops" }, 1));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { playMode, 1 }, "Reproduccion ref", StringArray { "Libre", "Bucle drop", "Sync host" }, 1));
    l.add (std::make_unique<AudioParameterBool>   (ParameterID { corrEnabled, 1 }, "Correccion ON", true));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { corrAmount, 1 }, "Cantidad", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f,
                                                   AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<AudioParameterBool>   (ParameterID { bassMono, 1 }, "Bass Mono", false));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { bassMonoHz, 1 }, "Bass Mono Hz",
                                                   NormalisableRange<float> (40.0f, 300.0f, 1.0f, 0.6f), 120.0f,
                                                   AudioParameterFloatAttributes().withLabel ("Hz")));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { balance, 1 }, "Balance", NormalisableRange<float> (-6.0f, 6.0f, 0.01f), 0.0f, dbAttr));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { outGain, 1 }, "Salida", NormalisableRange<float> (-24.0f, 12.0f, 0.01f), 0.0f, dbAttr));

    for (int k = 0; k < kNumBands; ++k)
    {
        const auto hz = String (formatHz (bandCenter (k)));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { midGain (k), 1 }, "Mid " + hz,
                                                      NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 0.0f, dbAttr));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { sideGain (k), 1 }, "Side " + hz,
                                                      NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 0.0f, dbAttr));
    }
    return l;
}

/** Lectura rápida (sin reservas de memoria) de los ajustes de corrección. */
struct CorrectionParamRefs
{
    std::array<std::atomic<float>*, kNumBands> mid {}, side {};
    std::atomic<float>* bassMonoOn = nullptr;
    std::atomic<float>* bassMonoFreq = nullptr;
    std::atomic<float>* bal = nullptr;
    std::atomic<float>* out = nullptr;

    void init (juce::AudioProcessorValueTreeState& s)
    {
        for (int k = 0; k < kNumBands; ++k)
        {
            mid[(size_t) k]  = s.getRawParameterValue (midGain (k));
            side[(size_t) k] = s.getRawParameterValue (sideGain (k));
        }
        bassMonoOn   = s.getRawParameterValue (bassMono);
        bassMonoFreq = s.getRawParameterValue (bassMonoHz);
        bal          = s.getRawParameterValue (balance);
        out          = s.getRawParameterValue (outGain);
    }

    CorrectionSettings read() const noexcept
    {
        CorrectionSettings c;
        for (int k = 0; k < kNumBands; ++k)
        {
            c.midGainDb[(size_t) k]  = mid[(size_t) k]->load();
            c.sideGainDb[(size_t) k] = side[(size_t) k]->load();
        }
        c.bassMonoOn   = bassMonoOn->load() > 0.5f;
        c.bassMonoHz   = bassMonoFreq->load();
        c.balanceDb    = bal->load();
        c.outputGainDb = out->load();
        return c;
    }
};

/** Escribe ajustes en los parámetros notificando al host (automatizable / deshacer del DAW). */
inline void writeSettings (juce::AudioProcessorValueTreeState& s, const CorrectionSettings& c)
{
    auto set = [&] (const juce::String& id, float v)
    {
        if (auto* p = s.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (v));
            p->endChangeGesture();
        }
    };
    for (int k = 0; k < kNumBands; ++k)
    {
        set (midGain (k),  c.midGainDb[(size_t) k]);
        set (sideGain (k), c.sideGainDb[(size_t) k]);
    }
    set (bassMono, c.bassMonoOn ? 1.0f : 0.0f);
    set (bassMonoHz, c.bassMonoHz);
    set (balance, c.balanceDb);
    set (outGain, c.outputGainDb);
}
} // namespace mi::params
