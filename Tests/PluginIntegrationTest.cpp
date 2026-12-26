// Test de integración "headless" del plugin completo (procesador real, sin GUI):
// carga de referencia, análisis de mezcla, recomendaciones, aplicación, A/B,
// level-match y guardado/restauración de estado.
#include <cstdio>
#include <thread>
#include "../Source/Plugin/PluginProcessor.h"

static int fails = 0, passes = 0;
#define CHECK(c, name) do { if (c) { ++passes; std::printf ("  ok   %s\n", name); } else { ++fails; std::printf ("  FAIL %s\n", name); } } while (0)

// El hilo principal ejecuta el bucle de mensajes; el test corre en otro hilo (como un host:
// hilo de audio + llamadas de UI protegidas con MessageManagerLock).
static void pump (int ms) { juce::Thread::sleep (ms); }
#define ON_MSG const juce::MessageManagerLock mml

/** Genera ruido estéreo filtrado: M y S independientes. */
static void makeSignal (juce::AudioBuffer<float>& buf, double fs, float sideAmp, float hiShelfDb, float lowSide, juce::Random& rnd)
{
    mi::Biquad shM, shS, lpS;
    shM.c = shS.c = mi::BiquadCoeffs::highShelf (fs, 5000, 0.707, hiShelfDb);
    lpS.c = mi::BiquadCoeffs::lowPass (fs, 120, 0.707);
    for (int i = 0; i < buf.getNumSamples(); ++i)
    {
        const float env = (i / (int) fs) % 8 < 6 ? 1.0f : 0.5f;      // pequeña variación dinámica
        const float m = shM.process ((rnd.nextFloat() * 2 - 1) * 0.3f * env);
        const float s = shS.process ((rnd.nextFloat() * 2 - 1) * sideAmp * env) + lpS.process ((rnd.nextFloat() * 2 - 1) * lowSide);
        buf.setSample (0, i, m + s);
        buf.setSample (1, i, m - s);
    }
}

static void playThrough (MixIntelligenceProcessor& p, const juce::AudioBuffer<float>& src, int block, juce::AudioBuffer<float>* out = nullptr)
{
    juce::AudioBuffer<float> b (2, block);
    juce::MidiBuffer midi;
    for (int pos = 0; pos + block <= src.getNumSamples(); pos += block)
    {
        b.copyFrom (0, 0, src, 0, pos, block);
        b.copyFrom (1, 0, src, 1, pos, block);
        p.processBlock (b, midi);
        if (out) { out->copyFrom (0, pos, b, 0, 0, block); out->copyFrom (1, pos, b, 1, 0, block); }
        if ((pos / block) % 64 == 0) pump (25);       // deja trabajar al hilo de análisis y al timer
    }
    pump (600);
}

static int runTests()
{
    const double fs = 48000.0;
    const int block = 512;
    juce::Random rnd (1234);

    std::printf ("\n== Plugin MIX INTELLIGENCE: test de integración ==\n");
    std::unique_ptr<MixIntelligenceProcessor> p;
    { ON_MSG; p.reset (dynamic_cast<MixIntelligenceProcessor*> (createPluginFilter())); }
    CHECK (p != nullptr, "Instancia del procesador");
    p->setPlayConfigDetails (2, 2, fs, block);
    p->prepareToPlay (fs, block);

    // Referencia: WAV a 44.1 kHz (fuerza el remuestreo a 48 kHz)
    const auto refFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mi_test_reference.wav");
    {
        const double refRate = 44100.0;
        juce::AudioBuffer<float> ref (2, (int) (refRate * 40));
        makeSignal (ref, refRate, 0.12f, 0.0f, 0.0f, rnd);
        for (int i = 0; i < (int) (refRate * 12); ++i) { ref.setSample (0, i, ref.getSample (0, i) * 0.2f); ref.setSample (1, i, ref.getSample (1, i) * 0.2f); }
        refFile.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (refFile), refRate, 2, 24, {}, 0));
        w->writeFromAudioSampleBuffer (ref, 0, ref.getNumSamples());
    }
    { ON_MSG; p->loadReference (0, refFile); }
    for (int i = 0; i < 300 && p->getLibrary().getStatus (0).state != mi::SlotStatus::Ready; ++i) pump (100);
    const auto st = p->getLibrary().getStatus (0);
    CHECK (st.state == mi::SlotStatus::Ready, "Referencia cargada, analizada y remuestreada");
    auto track = p->getLibrary().get (0);
    CHECK (track && std::abs (track->playRate - fs) < 1, "Buffer de reproducción a la frecuencia del host");
    if (track) std::printf ("       drop detectado: %.1f – %.1f s\n", track->analysis.dropStartSec, track->analysis.dropEndSec);
    CHECK (track && track->analysis.dropStartSec >= 11.0, "Drop detectado tras la intro");

    // Mezcla: menos agudos, más estrecha arriba y graves estéreo
    juce::AudioBuffer<float> mix (2, (int) (fs * 25));
    makeSignal (mix, fs, 0.05f, -5.0f, 0.15f, rnd);
    playThrough (*p, mix, block);
    auto v = p->getView();
    CHECK (v && v->mix && v->mix->valid, "Mezcla analizada en segundo plano");
    CHECK (v && v->recs.valid, "Recomendaciones generadas");
    const float scoreBefore = v ? v->recs.matchScore : 0;
    if (v && v->recs.valid)
    {
        std::printf ("\n--- Informe generado por el motor local ---\n%s\n-------------------------------------------\n\n", p->buildReport().toRawUTF8());
        bool hasMono = false, hasHi = false, hasWidth = false;
        for (auto& r : v->recs.recs)
        {
            hasMono  |= r.type == mi::RecType::BassMono;
            hasHi    |= r.type == mi::RecType::MidEq && r.band >= 8 && r.valueDb > 0;
            hasWidth |= r.type == mi::RecType::SideEq && r.valueDb > 0;
        }
        CHECK (hasMono, "Detecta graves estéreo => bass mono");
        CHECK (hasHi, "Detecta falta de agudos => realce en Mid");
        CHECK (hasWidth, "Detecta mezcla estrecha => más Side");
    }

    // Inspector a 500 Hz
    const auto pc = p->inspect (500.0f);
    std::printf ("       inspector 500 Hz: anchura %.0f %%, Mid %+.1f dB, Side %+.1f dB\n", pc.widthControlPct, pc.suggestedMidGainDb, pc.suggestedSideGainDb);
    CHECK (pc.valid && pc.widthControlPct > 150.0f, "Inspector 500 Hz recomienda ensanchar");

    // Aplicar todas
    { ON_MSG; p->applyRecommendations ({}); }
    pump (300);
    auto* pMono = p->apvts.getRawParameterValue (mi::params::bassMono);
    auto* pHi = p->apvts.getRawParameterValue (mi::params::midGain (9));
    std::printf ("       tras aplicar: bassMono=%d, Mid 10k-20k=%+.2f dB\n", (int) pMono->load(), pHi->load());
    CHECK (pMono->load() > 0.5f && pHi->load() > 1.0f, "Ajustes aplicados a los parámetros del plugin");
    CHECK (p->canUndo(), "Deshacer disponible");

    playThrough (*p, mix, block);
    v = p->getView();
    const float scoreAfter = v && v->recs.valid ? v->recs.matchScore : 0;
    std::printf ("       similitud: %.1f  =>  %.1f\n", scoreBefore, scoreAfter);
    CHECK (scoreAfter > scoreBefore + 5.0f, "La similitud mejora tras aplicar (medido por el propio plugin)");

    // A/B: escuchar la referencia con level-match
    if (auto* m = p->apvts.getParameter (mi::params::monitor)) m->setValueNotifyingHost (1.0f);
    juce::AudioBuffer<float> silence (2, (int) fs * 2), out (2, (int) fs * 2);
    silence.clear();
    playThrough (*p, silence, block, &out);
    const float rmsRef = out.getRMSLevel (0, (int) fs, (int) fs - block);
    std::printf ("       salida en modo REF (entrada en silencio): %.1f dBFS RMS, level-match %+.1f dB\n",
                 juce::Decibels::gainToDecibels (rmsRef), p->getView()->refGainDb);
    CHECK (rmsRef > 0.01f, "Modo B reproduce la referencia");
    if (auto* m = p->apvts.getParameter (mi::params::monitor)) m->setValueNotifyingHost (0.0f);

    // Estado
    juce::MemoryBlock state;
    p->getStateInformation (state);
    std::unique_ptr<MixIntelligenceProcessor> p2;
    { ON_MSG; p2.reset (dynamic_cast<MixIntelligenceProcessor*> (createPluginFilter())); }
    p2->setPlayConfigDetails (2, 2, fs, block);
    p2->prepareToPlay (fs, block);
    { ON_MSG; p2->setStateInformation (state.getData(), (int) state.getSize()); }
    for (int i = 0; i < 300 && p2->getLibrary().getStatus (0).state != mi::SlotStatus::Ready; ++i) pump (100);
    CHECK (std::abs (p2->apvts.getRawParameterValue (mi::params::midGain (9))->load() - pHi->load()) < 0.01f, "Estado: parámetros restaurados");
    CHECK (p2->getLibrary().getPath (0) == refFile.getFullPathName() && p2->getLibrary().getStatus (0).state == mi::SlotStatus::Ready,
           "Estado: referencia recargada desde disco");

    // Privacidad de la IA local
    CHECK (mi::LocalAIClient::isLocalEndpoint ("http://127.0.0.1:11434/api/generate"), "IA: 127.0.0.1 permitido");
    CHECK (mi::LocalAIClient::isLocalEndpoint ("http://localhost:1234/v1/chat/completions"), "IA: localhost permitido");
    CHECK (! mi::LocalAIClient::isLocalEndpoint ("https://api.example.com/v1/chat"), "IA: servidor remoto bloqueado");
    CHECK (! mi::LocalAIClient::isLocalEndpoint ("http://localhost.evil.com/x"), "IA: dominio engañoso bloqueado");
    const auto prompt = p->buildAIPrompt ({});
    CHECK (prompt.contains ("Hardstyle") && prompt.contains ("LUFS"), "IA: prompt con medidas numéricas (sin audio)");

    {
        ON_MSG;
        p2.reset();
        p->releaseResources();
        p.reset();
    }
    refFile.deleteFile();
    std::printf ("\nResultado: %d correctos, %d fallos\n", passes, fails);
    return fails == 0 ? 0 : 1;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    int result = 1;
    std::thread worker ([&result]
    {
        result = runTests();
        juce::MessageManager::getInstance()->stopDispatchLoop();
    });
    juce::MessageManager::getInstance()->runDispatchLoop();
    worker.join();
    return result;
}
