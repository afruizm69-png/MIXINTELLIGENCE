// Tests del núcleo DSP de MIX INTELLIGENCE (sin framework externo).
// Compilar:  cmake -B build -DMI_BUILD_TESTS=ON -DMI_CORE_ONLY=ON && cmake --build build && ./build/mi_core_tests
#include <cstdio>
#include <cstdint>
#include <ctime>
#include <vector>
#include <string>
#include "../Source/Core/Analyzer.h"
#include "../Source/Core/OfflineAnalysis.h"
#include "../Source/Core/ComparisonEngine.h"
#include "../Source/Core/RecommendationEngine.h"
#include "../Source/Core/CorrectionProcessor.h"
#include "../Source/Core/ExplanationBuilder.h"

using namespace mi;

static int failures = 0, passes = 0;
#define CHECK_NEAR(val, expected, tol, name) do { \
    const double v_ = (val), e_ = (expected); \
    if (std::abs (v_ - e_) <= (tol)) { ++passes; std::printf ("  ok   %-58s %10.3f (esperado %.3f ±%.2f)\n", name, v_, e_, (double)(tol)); } \
    else { ++failures; std::printf ("  FAIL %-58s %10.3f (esperado %.3f ±%.2f)\n", name, v_, e_, (double)(tol)); } } while (0)
#define CHECK(cond, name) do { if (cond) { ++passes; std::printf ("  ok   %s\n", name); } \
    else { ++failures; std::printf ("  FAIL %s\n", name); } } while (0)

struct Rng
{
    uint64_t s;
    explicit Rng (uint64_t seed) : s (seed) {}
    float next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (float) ((double) (s >> 11) / 9007199254740992.0 * 2.0 - 1.0); }
};

struct Stereo
{
    std::vector<float> l, r;
    explicit Stereo (size_t n = 0) : l (n), r (n) {}
    size_t size() const { return l.size(); }
};

static AnalysisSnapshot analyse (const Stereo& s, double fs, FocusMode focus = FocusMode::FullSong)
{
    Analyzer a; a.prepare (fs);
    AnalyzerConfig c; c.focus = focus; a.setConfig (c);
    for (size_t p = 0; p < s.size(); p += 512)
    {
        const int n = (int) std::min<size_t> (512, s.size() - p);
        a.process (s.l.data() + p, s.r.data() + p, n);
    }
    return a.makeSnapshot();
}

/** Genera M y S independientes: L = M + S, R = M − S. Opcionalmente filtra. */
static Stereo makeMS (size_t n, float midAmp, float sideAmp, uint64_t seed,
                      Biquad* midFilter = nullptr, Biquad* sideFilter = nullptr)
{
    Rng a (seed), b (seed * 7919 + 13);
    Stereo s (n);
    for (size_t i = 0; i < n; ++i)
    {
        float m = a.next() * midAmp, sd = b.next() * sideAmp;
        if (midFilter) m = midFilter->process (m);
        if (sideFilter) sd = sideFilter->process (sd);
        s.l[i] = m + sd; s.r[i] = m - sd;
    }
    return s;
}

int main()
{
    const double fs = 48000.0;

    std::printf ("\n== Sonoridad (EBU Tech 3341, caso 1: seno 1 kHz −23 dBFS estéreo) ==\n");
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        Stereo s ((size_t) (rate * 20));
        const float A = (float) dbToAmp (-23.0);
        for (size_t i = 0; i < s.size(); ++i) s.l[i] = s.r[i] = A * (float) std::sin (2 * kPi * 1000.0 * i / rate);
        LoudnessMeter m; m.prepare (rate); m.process (s.l.data(), s.r.data(), (int) s.size());
        char name[96];
        std::snprintf (name, sizeof name, "Integrated @ %.1f kHz", rate / 1000); CHECK_NEAR (m.integrated(), -23.0, 0.1, name);
        std::snprintf (name, sizeof name, "Short-term @ %.1f kHz", rate / 1000); CHECK_NEAR (m.shortTerm(), -23.0, 0.1, name);
        std::snprintf (name, sizeof name, "Momentary @ %.1f kHz", rate / 1000); CHECK_NEAR (m.momentary(), -23.0, 0.1, name);
    }

    std::printf ("\n== Gating (EBU 3341 caso 3/5: tramos a −36/−23/−36 dBFS) ==\n");
    {
        std::vector<std::pair<double, double>> segs { { 10, -36 }, { 60, -23 }, { 10, -36 } };
        Stereo s; for (auto& sg : segs) { size_t n = (size_t) (sg.first * fs); float A = (float) dbToAmp (sg.second);
            for (size_t i = 0; i < n; ++i) { float v = A * (float) std::sin (2 * kPi * 1000.0 * (s.l.size()) / fs); s.l.push_back (v); s.r.push_back (v); } }
        LoudnessMeter m; m.prepare (fs); m.process (s.l.data(), s.r.data(), (int) s.size());
        CHECK_NEAR (m.integrated(), -23.0, 0.1, "Integrated con gating relativo");
    }

    std::printf ("\n== True Peak (seno fs/4 con fase 45°: picos de muestra a −3 dB) ==\n");
    {
        Stereo s ((size_t) fs);
        for (size_t i = 0; i < s.size(); ++i) s.l[i] = s.r[i] = (float) std::sin (2 * kPi * 0.25 * i + kPi / 4);
        TruePeakMeter tp; tp.prepare (fs); tp.process (s.l.data(), s.r.data(), (int) s.size());
        CHECK_NEAR (tp.samplePeakDb(), -3.01, 0.05, "Sample peak");
        CHECK_NEAR (tp.truePeakDb(), 0.0, 0.3, "True peak (sobremuestreo x4)");
    }

    std::printf ("\n== Espectro, Mid/Side, correlación y balance ==\n");
    {
        Stereo s ((size_t) (fs * 5));
        const float A = 0.5f;
        for (size_t i = 0; i < s.size(); ++i) s.l[i] = s.r[i] = A * (float) std::sin (2 * kPi * 500.0 * i / fs);
        auto snap = analyse (s, fs);
        auto b = snap.measure (400, 630);
        CHECK_NEAR (b.totalDb, ampToDb (A) - 3.0103, 0.15, "Seno 500 Hz: potencia de banda = A²/2");
        CHECK_NEAR (b.correlation, 1.0, 0.001, "Mono: correlación +1");
        CHECK (b.sideToMidDb <= -59.0f, "Mono: Side/Mid = −∞");

        for (size_t i = 0; i < s.size(); ++i) s.r[i] = -s.l[i];
        snap = analyse (s, fs); b = snap.measure (400, 630);
        CHECK_NEAR (b.correlation, -1.0, 0.001, "Contrafase: correlación −1");

        for (size_t i = 0; i < s.size(); ++i) s.r[i] = s.l[i] * 0.5f;
        snap = analyse (s, fs); b = snap.measure (400, 630);
        CHECK_NEAR (b.balanceDb, -6.02, 0.05, "R a −6 dB: balance −6 dB (izquierda)");

        auto noise = makeMS ((size_t) (fs * 10), 0.0f, 0.0f, 1);
        Rng ra (11), rb (12);
        for (size_t i = 0; i < noise.size(); ++i) { noise.l[i] = ra.next() * 0.3f; noise.r[i] = rb.next() * 0.3f; }
        snap = analyse (noise, fs);
        CHECK_NEAR (snap.overall.correlation, 0.0, 0.03, "Ruido L/R independiente: correlación ~0");
        CHECK_NEAR (snap.overall.sideToMidDb, 0.0, 0.2, "Ruido L/R independiente: Side/Mid ~0 dB");
        CHECK_NEAR (snap.overall.widthPct, 50.0, 1.0, "Ruido L/R independiente: anchura 50 %");
    }

    std::printf ("\n== Compensación de sonoridad (mezcla = referencia −6 dB) ==\n");
    {
        auto ref = makeMS ((size_t) (fs * 15), 0.3f, 0.1f, 5);
        Stereo mix = ref;
        for (size_t i = 0; i < mix.size(); ++i) { mix.l[i] *= 0.5f; mix.r[i] *= 0.5f; }
        auto sr = analyse (ref, fs), sm = analyse (mix, fs);
        auto cmp = ComparisonEngine::compare (sm, sr);
        float maxDiff = 0; for (auto& b : cmp.bands) maxDiff = std::max (maxDiff, std::abs (b.midDiffDb));
        CHECK_NEAR (cmp.loudnessOffsetDb, -6.02, 0.1, "Offset de sonoridad detectado");
        CHECK_NEAR (cmp.lufsDiff, -6.02, 0.1, "Diferencia LUFS");
        CHECK_NEAR (maxDiff, 0.0, 0.05, "Diferencias tonales tras compensar = 0");
        auto rr = RecommendationEngine::analyse (cmp, sm, sr, getGenreProfile (Genre::Hardstyle), {});
        int eq = 0; for (auto& r : rr.recs) eq += (r.type == RecType::MidEq);
        CHECK (eq == 0, "Ninguna recomendación de EQ por diferencia de volumen");
    }

    std::printf ("\n== Inspector a 500 Hz: anchura M/S ==\n");
    {
        auto ref = makeMS ((size_t) (fs * 15), 0.3f, 0.15f, 21);   // S/M = −6 dB
        auto mix = makeMS ((size_t) (fs * 15), 0.3f, 0.075f, 22);  // S/M = −12 dB
        auto sr = analyse (ref, fs), sm = analyse (mix, fs);
        auto p = ComparisonEngine::compareAt (sm, sr, 500.0f);
        CHECK_NEAR (p.mix.sideToMidDb, -12.04, 0.6, "S/M mezcla a 500 Hz");
        CHECK_NEAR (p.ref.sideToMidDb, -6.02, 0.6, "S/M referencia a 500 Hz");
        CHECK_NEAR (p.widthControlPct, 200.0, 15.0, "Control de anchura necesario = 200 %");
        std::printf ("\n%s\n", ExplanationBuilder::describePoint (p, getGenreProfile (Genre::Hardstyle)).c_str());
    }

    std::printf ("== Recomendación de EQ + aplicación + re-análisis (bucle cerrado) ==\n");
    {
        auto ref = makeMS ((size_t) (fs * 20), 0.3f, 0.1f, 31);
        Biquad shelfM; shelfM.c = BiquadCoeffs::highShelf (fs, 5000, 0.707, -5.0);
        Biquad shelfS; shelfS.c = BiquadCoeffs::highShelf (fs, 5000, 0.707, -5.0);
        Biquad bumpM;  bumpM.c  = BiquadCoeffs::peak (fs, 425, 1.4, 3.0);
        auto mix = makeMS ((size_t) (fs * 20), 0.3f, 0.1f, 32, &shelfM, &shelfS);
        for (size_t i = 0; i < mix.size(); ++i)
        {
            const float m = 0.5f * (mix.l[i] + mix.r[i]), s = 0.5f * (mix.l[i] - mix.r[i]);
            const float m2 = bumpM.process (m);
            mix.l[i] = m2 + s; mix.r[i] = m2 - s;
        }
        auto sr = analyse (ref, fs), sm = analyse (mix, fs);
        auto cmp = ComparisonEngine::compare (sm, sr);
        const auto& prof = getGenreProfile (Genre::Trance);
        auto rr = RecommendationEngine::analyse (cmp, sm, sr, prof, {});
        std::printf ("  Mid diff por banda antes: ");
        for (auto& b : cmp.bands) std::printf ("%+.1f ", b.midDiffDb);
        std::printf ("\n  Score antes: %.1f\n", rr.matchScore);
        CHECK (rr.proposed.midGainDb[8] > 1.5f && rr.proposed.midGainDb[9] > 1.5f, "Recomienda realzar brillo/aire en Mid");
        CHECK (rr.proposed.midGainDb[4] < -1.0f, "Recomienda recortar ~500 Hz en Mid");

        // Aplicar con el procesador de corrección y volver a medir (2 iteraciones)
        CorrectionSettings settings;
        float scoreBefore = rr.matchScore, scoreAfter = 0;
        for (int iter = 0; iter < 2; ++iter)
        {
            settings = rr.proposed;
            CorrectionProcessor cp; cp.prepare (fs); cp.setSettings (settings, 1.0f, true); cp.reset();
            Stereo out = mix;
            for (size_t p = 0; p < out.size(); p += 256)
                cp.process (out.l.data() + p, out.r.data() + p, (int) std::min<size_t> (256, out.size() - p));
            sm = analyse (out, fs);
            cmp = ComparisonEngine::compare (sm, sr);
            rr = RecommendationEngine::analyse (cmp, sm, sr, prof, settings);
            scoreAfter = rr.matchScore;
            std::printf ("  Iteración %d — Mid diff: ", iter + 1);
            for (auto& b : cmp.bands) std::printf ("%+.1f ", b.midDiffDb);
            std::printf (" score %.1f\n", scoreAfter);
        }
        CHECK (scoreAfter > scoreBefore + 10.0f, "La similitud sube tras aplicar las correcciones");
        float maxDiff = 0; for (int k = 1; k < kNumBands; ++k) maxDiff = std::max (maxDiff, std::abs (cmp.bands[(size_t) k].midDiffDb));
        CHECK (maxDiff < 1.5f, "Diferencias residuales < 1.5 dB en todas las bandas");
    }

    std::printf ("\n== Graves estéreo => bass mono ==\n");
    {
        Biquad lpS; lpS.c = BiquadCoeffs::lowPass (fs, 120, 0.707);
        auto ref = makeMS ((size_t) (fs * 15), 0.3f, 0.0f, 41);
        auto mix = makeMS ((size_t) (fs * 15), 0.3f, 0.25f, 42, nullptr, &lpS);   // Side solo en graves
        auto sr = analyse (ref, fs), sm = analyse (mix, fs);
        auto cmp = ComparisonEngine::compare (sm, sr);
        auto rr = RecommendationEngine::analyse (cmp, sm, sr, getGenreProfile (Genre::Rawstyle), {});
        bool bm = false; for (auto& r : rr.recs) bm |= (r.type == RecType::BassMono);
        CHECK (bm, "Detecta Side en graves y recomienda bass mono");
        CHECK (rr.proposed.bassMonoOn, "Ajuste propuesto activa bass mono");

        CorrectionProcessor cp; cp.prepare (fs); cp.setSettings (rr.proposed, 1.0f, true); cp.reset();
        Stereo out = mix;
        for (size_t p = 0; p < out.size(); p += 256) cp.process (out.l.data() + p, out.r.data() + p, (int) std::min<size_t> (256, out.size() - p));
        auto so = analyse (out, fs);
        std::printf ("  S/M 45–90 Hz antes %.1f dB, después %.1f dB (corte %.0f Hz)\n",
                     sm.bands[1].sideToMidDb, so.bands[1].sideToMidDb, rr.proposed.bassMonoHz);
        CHECK (so.bands[1].sideToMidDb < sm.bands[1].sideToMidDb - 20.0f, "Bass mono reduce el Side en graves > 20 dB");
    }

    std::printf ("\n== Ajuste de EQ (fit de bandas solapadas) ==\n");
    {
        std::array<float, kNumBands> t {}; t[4] = 3.0f; t[5] = 3.0f; t[6] = -2.0f;
        auto g = CorrectionProcessor::fitGains (t, fs);
        for (int k = 0; k < kNumBands; ++k)
        {
            char name[64]; std::snprintf (name, sizeof name, "Respuesta en centro banda %d", k);
            CHECK_NEAR (CorrectionProcessor::responseDb (g, bandCenter (k), fs), t[(size_t) k], 0.1, name);
        }
    }

    std::printf ("\n== Detección del drop (offline) ==\n");
    {
        Stereo s;
        auto q1 = makeMS ((size_t) (fs * 30), 0.03f, 0.01f, 51), d = makeMS ((size_t) (fs * 20), 0.4f, 0.1f, 52), q2 = makeMS ((size_t) (fs * 20), 0.03f, 0.01f, 53);
        for (auto* part : { &q1, &d, &q2 }) { s.l.insert (s.l.end(), part->l.begin(), part->l.end()); s.r.insert (s.r.end(), part->r.begin(), part->r.end()); }
        auto res = analyseOffline (s.l.data(), s.r.data(), (long long) s.size(), fs);
        std::printf ("  Drop detectado: %.1f s – %.1f s\n", res.dropStartSec, res.dropEndSec);
        CHECK (res.ok, "Análisis offline correcto");
        CHECK (res.dropStartSec >= 29.0 && res.dropEndSec <= 51.0, "Drop localizado dentro del tramo fuerte (30–50 s)");
        CHECK_NEAR (res.drops.loud.focusLoudness, res.full.loud.maxShortTerm, 1.0, "Sonoridad del foco 'drops' ≈ máx short-term");
        CHECK (res.drops.analysedSeconds < 22.0 && res.drops.analysedSeconds > 15.0, "Modo drops solo analiza el tramo fuerte");
    }

    std::printf ("\n== Rendimiento (análisis offline de 3 min estéreo @ 48 kHz) ==\n");
    {
        auto s = makeMS ((size_t) (fs * 180), 0.3f, 0.1f, 61);
        const auto t0 = std::clock();
        auto res = analyseOffline (s.l.data(), s.r.data(), (long long) s.size(), fs);
        const double secs = (double) (std::clock() - t0) / CLOCKS_PER_SEC;
        std::printf ("  %.2f s de CPU para 180 s de audio (2 pasadas) => %.0fx tiempo real\n", secs, 180.0 / secs);
        CHECK (res.ok && secs < 30.0, "Análisis offline razonablemente rápido");

        CorrectionProcessor cp; cp.prepare (fs);
        CorrectionSettings cs; for (int k = 0; k < kNumBands; ++k) { cs.midGainDb[(size_t) k] = 1.0f; cs.sideGainDb[(size_t) k] = -1.0f; }
        cs.bassMonoOn = true;
        cp.setSettings (cs, 1.0f, true);
        const auto t1 = std::clock();
        for (size_t p = 0; p + 512 <= s.size(); p += 512) cp.process (s.l.data() + p, s.r.data() + p, 512);
        const double cs2 = (double) (std::clock() - t1) / CLOCKS_PER_SEC;
        std::printf ("  Procesador de corrección: %.1f%% de un núcleo en tiempo real\n", 100.0 * cs2 / 180.0);
    }

    std::printf ("\nResultado: %d correctos, %d fallos\n", passes, failures);
    return failures == 0 ? 0 : 1;
}
