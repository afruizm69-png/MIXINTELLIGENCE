#pragma once
// Medidor de sonoridad ITU-R BS.1770-4 / EBU R128:
//  - Momentary (400 ms), Short-term (3 s), Integrated (gating -70 LUFS / -10 LU)
//  - LRA (EBU Tech 3342)
#include <vector>
#include <deque>
#include <cmath>
#include "Biquad.h"

namespace mi
{
class LoudnessMeter
{
public:
    static constexpr float kSilence = -144.0f;

    void prepare (double sampleRate);
    void reset();

    /** Procesa audio estéreo (las dos señales pueden apuntar al mismo buffer para mono). */
    void process (const float* left, const float* right, int numSamples);

    float momentary() const noexcept      { return momentaryLufs; }
    float shortTerm() const noexcept      { return shortTermLufs; }
    float maxMomentary() const noexcept   { return maxMomentaryLufs; }
    float maxShortTerm() const noexcept   { return maxShortTermLufs; }
    bool  hasShortTerm() const noexcept   { return subBlocks.size() >= 30; }
    float integrated() const;
    float loudnessRange() const;

    /** Contador de sub-bloques de 100 ms completados (para sincronizar otras medidas). */
    long long subBlockCount() const noexcept { return numSubBlocks; }
    int  subBlockLength() const noexcept     { return subLen; }

    /** Historial de short-term (uno por cada 100 ms tras los 3 s iniciales). */
    const std::vector<float>& shortTermHistory() const noexcept { return stHistory; }

    /** Potencia K-weighting |H(f)|² para una frecuencia: usado por el análisis espectral. */
    static double kWeightingPower (double f, double fs);

    static double energyToLufs (double e) { return e > 0 ? -0.691 + 10.0 * std::log10 (e) : kSilence; }

private:
    static void designKWeighting (double fs, BiquadCoeffs& pre, BiquadCoeffs& rlb);

    double fs = 48000.0;
    Biquad preL, preR, rlbL, rlbR;
    int subLen = 4800;
    int subCount = 0;
    double subAcc = 0.0;
    long long numSubBlocks = 0;

    std::deque<double> subBlocks;            // energías de los últimos 30 sub-bloques
    std::vector<float> blockEnergies;        // bloques de 400 ms (solape 75 %) para integrated
    std::vector<float> stEnergies;           // bloques de 3 s para LRA
    std::vector<float> stHistory;

    float momentaryLufs = kSilence, shortTermLufs = kSilence;
    float maxMomentaryLufs = kSilence, maxShortTermLufs = kSilence;
};
} // namespace mi
