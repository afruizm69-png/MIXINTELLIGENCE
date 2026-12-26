#pragma once
// Analizador completo: sonoridad + true peak + espectro M/S + dinámica.
// Sin dependencias de framework: se usa igual en tiempo real (mezcla) y offline (referencias).
#include <deque>
#include "LoudnessMeter.h"
#include "TruePeakMeter.h"
#include "SpectralAnalyzer.h"

namespace mi
{
enum class FocusMode
{
    FullSong = 0,   // toda la canción (excepto silencios)
    Drops    = 1    // solo las secciones más fuertes (drops / clímax): crucial en hard dance
};

struct AnalyzerConfig
{
    FocusMode focus = FocusMode::FullSong;
    float dropRangeLU = 4.0f;          // tramos con short-term >= (máximo - rango)
    float fixedDropThreshold = -1000;  // si > -1000 se usa este umbral fijo (análisis offline 2 pasadas)
};

class Analyzer
{
public:
    void prepare (double sampleRate);
    void reset();
    void setConfig (const AnalyzerConfig& c) { config = c; }
    const AnalyzerConfig& getConfig() const noexcept { return config; }

    void process (const float* left, const float* right, int numSamples);

    AnalysisSnapshot makeSnapshot (bool includeLiveCurves = true) const;

    const LoudnessMeter& loudness() const noexcept { return lm; }
    double secondsProcessed() const noexcept { return samplesProcessed / fs; }

private:
    void onSubBlock();
    bool acceptSpectralFrames() const;

    double fs = 48000.0;
    AnalyzerConfig config;
    LoudnessMeter lm;
    TruePeakMeter tp;
    SpectralAnalyzer spec;

    long long lastSubBlock = 0;
    double samplesProcessed = 0;

    // RMS
    double rmsAcc = 0.0; double rmsCount = 0.0;

    // PSR: picos por sub-bloque (100 ms) de los últimos 3 s
    std::deque<double> tpWindow;
    double psrSum = 0.0; double psrCount = 0.0;

    // Punch del low-end (factor de cresta 40–150 Hz sobre Mid)
    Biquad lowHp1, lowHp2, lowLp1, lowLp2;
    double lowPeak = 0.0, lowAcc = 0.0; int lowCount = 0;
    double crestSum = 0.0; double crestCount = 0.0;

    // Sonoridad del foco
    double focusEnergy = 0.0; double focusCount = 0.0;

    std::vector<float> curveFreqs;
};
} // namespace mi
