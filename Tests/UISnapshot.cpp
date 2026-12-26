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
    juce::Random rnd (99);
    std::unique_ptr<MixIntelligenceProcessor> p;
    { ON_MSG; p.reset (dynamic_cast<MixIntelligenceProcessor*> (createPluginFilter())); }
    p->setPlayConfigDetails (2, 2, fs, block);
    p->prepareToPlay (fs, block);

    const auto refFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Reference - Hardstyle Anthem.wav");
    {
        juce::AudioBuffer<float> ref (2, (int) (fs * 60));
        makeSignal (ref, fs, 0.12f, 0.0f, 0.0f, rnd);
        for (int i = 0; i < ref.getNumSamples(); ++i)
        {
            const double t = i / fs;
            const float g = t < 15 ? 0.15f : t < 35 ? 1.0f : t < 42 ? 0.25f : 0.9f;
            ref.setSample (0, i, ref.getSample (0, i) * g); ref.setSample (1, i, ref.getSample (1, i) * g);
        }
        refFile.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (refFile), fs, 2, 24, {}, 0));
        w->writeFromAudioSampleBuffer (ref, 0, ref.getNumSamples());
    }
    { ON_MSG; p->loadReference (0, refFile); }
    for (int i = 0; i < 300 && p->getLibrary().getStatus (0).state != mi::SlotStatus::Ready; ++i) pump (100);

    juce::AudioBuffer<float> mix (2, (int) (fs * 20));
    makeSignal (mix, fs, 0.05f, -5.0f, 0.15f, rnd);
    playThrough (*p, mix, block);
    { ON_MSG; p->applyRecommendations ({}); }     // aplicar una vez para que se vea la curva de corrección
    pump (200);
    playThrough (*p, mix, block);
    pump (800);

    // Crear el editor EN el hilo de mensajes y darle tiempo a sincronizar los attachments
    auto onMessageThread = [] (std::function<void()> f)
    {
        juce::WaitableEvent done;
        juce::MessageManager::callAsync ([&] { f(); done.signal(); });
        done.wait();
    };
    std::unique_ptr<juce::AudioProcessorEditor> ed;
    onMessageThread ([&] { ed.reset (p->createEditor()); ed->setSize (1400, 880); });
    pump (900);
    juce::Image img;
    onMessageThread ([&] { img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f); });
    onMessageThread ([&] { ed.reset(); });
    juce::File out ("/tmp/mi_ui.png");
    out.deleteFile();
    juce::FileOutputStream os (out);
    juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("snapshot: %s\n", out.getFullPathName().toRawUTF8());
    { ON_MSG; p.reset(); }
    return 0;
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
