#pragma once
// Análisis espectral estéreo STFT (Welch, Hann, 50 % solape).
// Una sola FFT compleja por trama: z = wL + j·wR.
#include <vector>
#include <complex>
#include "FFT.h"
#include "AnalysisTypes.h"

namespace mi
{
class SpectralAnalyzer
{
public:
    void prepare (double sampleRate);
    void reset();

    /** Constante de tiempo del espectro "en vivo" (para la vista en tiempo real). */
    void setLiveTimeConstant (double seconds);

    /** accept = si esta trama debe entrar en el promedio integrado (gating por foco/drop). */
    void process (const float* left, const float* right, int numSamples, bool accept);

    const BinSpectrum& integrated() const noexcept { return integ; }
    const BinSpectrum& live() const noexcept       { return liveSpec; }
    double acceptedSeconds() const noexcept        { return integ.frames * hop / fs; }

    /** Curva suavizada a fracción de octava en frecuencias log (energía por banda => rosa = plano). */
    static void makeCurve (const BinSpectrum& s, const std::vector<float>& freqs, double octaveFraction,
                           std::vector<float>* totalDb, std::vector<float>* midDb, std::vector<float>* sideDb);

    static std::vector<float> defaultCurveFrequencies (int numPoints = 120);

private:
    void processFrame (bool accept);

    double fs = 48000.0;
    int n = 8192, hop = 4096;
    FFT fft { 13 };
    std::vector<float> window, bufL, bufR;
    std::vector<std::complex<float>> work;
    int writePos = 0, sinceLastFrame = 0, filled = 0;
    double scale = 1.0, liveAlpha = 0.2;
    BinSpectrum integ, liveSpec;
};
} // namespace mi
