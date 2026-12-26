#pragma once
#include <vector>
#include <array>
#include <memory>
#include <string>
#include "MIBands.h"

namespace mi
{
/** Espectro acumulado por bin (promedio de Welch). Guarda L, R y la parte real
    del espectro cruzado L·R*: con eso se derivan Mid, Side, correlación y balance
    de cualquier rango de frecuencias (teorema de Parseval). */
struct BinSpectrum
{
    double sampleRate = 0.0;
    int    fftSize = 0;
    double binHz = 0.0;
    double frames = 0.0;                 // nº de tramas acumuladas (o 1 para el promedio exponencial)
    std::vector<double> pl, pr, cr;      // potencias (escaladas a media cuadrática)
    std::vector<double> kw;              // ponderación K² por bin (para sonoridad espectral)

    bool valid() const noexcept { return frames > 0.0 && ! pl.empty(); }

    struct Sums
    {
        double l = 0, r = 0, c = 0;
        double mid()   const noexcept { return std::max (0.0, (l + r + 2.0 * c) * 0.25); }   // M = (L+R)/2
        double side()  const noexcept { return std::max (0.0, (l + r - 2.0 * c) * 0.25); }   // S = (L-R)/2
        double total() const noexcept { return (l + r) * 0.5; }                               // = mid + side
    };

    Sums sum (double loHz, double hiHz) const
    {
        Sums s;
        if (! valid()) return s;
        const int k0 = std::max (1, (int) std::ceil (loHz / binHz));
        const int k1 = std::min ((int) pl.size() - 1, (int) std::ceil (hiHz / binHz) - 1);
        for (int k = k0; k <= k1; ++k)
        {
            s.l += pl[(size_t) k]; s.r += pr[(size_t) k]; s.c += cr[(size_t) k];
        }
        // Bandas muy estrechas (menos de un bin): interpolamos el bin más cercano.
        if (k1 < k0)
        {
            const int k = std::clamp ((int) std::lround (std::sqrt (loHz * hiHz) / binHz), 1, (int) pl.size() - 1);
            s.l = pl[(size_t) k]; s.r = pr[(size_t) k]; s.c = cr[(size_t) k];
        }
        const double inv = 1.0 / frames;
        s.l *= inv; s.r *= inv; s.c *= inv;
        return s;
    }

    /** Sonoridad equivalente (LUFS aprox.) a partir del espectro ponderado K. */
    double spectralLoudness() const
    {
        if (! valid() || kw.size() != pl.size()) return -144.0;
        double e = 0.0;
        for (size_t k = 1; k < pl.size(); ++k) e += (pl[k] + pr[k]) * kw[k];
        e /= frames;
        return e > 0 ? -0.691 + 10.0 * std::log10 (e) : -144.0;
    }
};

struct BandMetrics
{
    float lo = 0, hi = 0;
    float midDb = -200, sideDb = -200, totalDb = -200;
    float sideToMidDb = -60;      // relación Side/Mid en dB
    float widthPct = 0;           // S / (M+S) en %
    float correlation = 1;        // -1..+1
    float balanceDb = 0;          // R - L (positivo => desplazado a la derecha)

    static BandMetrics fromSums (const BinSpectrum::Sums& s, float lo, float hi)
    {
        BandMetrics b;
        b.lo = lo; b.hi = hi;
        const double m = s.mid(), sd = s.side();
        b.midDb   = (float) toDb (m);
        b.sideDb  = (float) toDb (sd);
        b.totalDb = (float) toDb (m + sd);
        b.sideToMidDb = (float) std::clamp (toDb (sd) - toDb (m), -60.0, 30.0);
        b.widthPct = (m + sd) > 0 ? (float) (100.0 * sd / (m + sd)) : 0.0f;
        b.correlation = (s.l > 1e-20 && s.r > 1e-20) ? (float) std::clamp (s.c / std::sqrt (s.l * s.r), -1.0, 1.0) : 1.0f;
        b.balanceDb = (float) std::clamp (toDb (s.r) - toDb (s.l), -40.0, 40.0);
        return b;
    }
};

struct LoudnessStats
{
    float integrated   = -144;   // LUFS
    float shortTerm    = -144;   // LUFS (actual)
    float momentary    = -144;   // LUFS (actual)
    float maxShortTerm = -144;
    float maxMomentary = -144;
    float lra          = 0;      // LU
    float truePeak     = -144;   // dBTP
    float samplePeak   = -144;   // dBFS
    float rms          = -144;   // dBFS (media de canales, sin +3 dB)
    float psr          = 0;      // Peak-to-Short-term Ratio medio (dB)
    float plr          = 0;      // Peak-to-Loudness Ratio (TP - Integrated)
    float lowEndCrest  = 0;      // factor de cresta 40–150 Hz (punch del kick), dB
    float focusLoudness = -144;  // sonoridad de los tramos analizados (drop o canción completa)
};

struct AnalysisSnapshot
{
    bool   valid = false;
    double sampleRate = 0;
    double seconds = 0;
    double analysedSeconds = 0;     // segundos que han entrado en el análisis espectral
    LoudnessStats loud;
    std::array<BandMetrics, kNumBands> bands {};
    BandMetrics overall;            // 20 Hz – 20 kHz
    double spectralLoudness = -144; // para compensación de sonoridad

    // Curvas para visualización (1/6 de octava, frecuencias logarítmicas)
    std::vector<float> curveFreqs, curveMidDb, curveSideDb, curveTotalDb;     // integrado
    std::vector<float> liveTotalDb, liveMidDb, liveSideDb;                    // tiempo real
    std::vector<float> stHistory;                                             // short-term (100 ms)

    std::shared_ptr<const BinSpectrum> spectrum;   // para consultas en cualquier frecuencia

    BandMetrics measure (double loHz, double hiHz) const
    {
        if (! spectrum) return {};
        return BandMetrics::fromSums (spectrum->sum (loHz, hiHz), (float) loHz, (float) hiHz);
    }
};
} // namespace mi
