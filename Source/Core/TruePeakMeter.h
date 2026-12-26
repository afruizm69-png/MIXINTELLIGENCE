#pragma once
// True Peak (ITU-R BS.1770-4 Anexo 2): sobremuestreo polifásico x4 (x2 a 88.2/96 kHz).
#include <vector>
#include <array>
#include <cmath>
#include "MIBands.h"

namespace mi
{
class TruePeakMeter
{
public:
    void prepare (double sampleRate);
    void reset();
    void process (const float* left, const float* right, int numSamples);

    float truePeakDb() const noexcept    { return (float) ampToDb (maxTp); }
    float samplePeakDb() const noexcept  { return (float) ampToDb (maxSp); }

    /** Máximo true-peak (lineal) desde la última llamada; reinicia el acumulador de bloque. */
    double takeBlockPeak() noexcept { const double p = blockTp; blockTp = 0.0; return p; }

    int oversampling() const noexcept { return factor; }

private:
    static constexpr int kTapsPerPhase = 12;
    int factor = 4;
    std::vector<std::array<double, kTapsPerPhase>> phases;
    std::array<double, kTapsPerPhase> histL {}, histR {};
    int histPos = 0;
    double maxTp = 0.0, maxSp = 0.0, blockTp = 0.0;

    inline double runPhases (const std::array<double, kTapsPerPhase>& hist) const noexcept;
};
} // namespace mi
