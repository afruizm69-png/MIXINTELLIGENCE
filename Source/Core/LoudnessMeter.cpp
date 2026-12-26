#include "LoudnessMeter.h"
#include <algorithm>
#include <numeric>

namespace mi
{
void LoudnessMeter::designKWeighting (double rate, BiquadCoeffs& pre, BiquadCoeffs& rlb)
{
    // Diseño analítico válido para cualquier frecuencia de muestreo
    // (mismas constantes que la implementación de referencia libebur128).
    {
        const double f0 = 1681.974450955533;
        const double G  = 3.999843853973347;
        const double Q  = 0.7071752369554196;
        const double K  = std::tan (kPi * f0 / rate);
        const double Vh = std::pow (10.0, G / 20.0);
        const double Vb = std::pow (Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        pre.b0 = (Vh + Vb * K / Q + K * K) / a0;
        pre.b1 = 2.0 * (K * K - Vh) / a0;
        pre.b2 = (Vh - Vb * K / Q + K * K) / a0;
        pre.a1 = 2.0 * (K * K - 1.0) / a0;
        pre.a2 = (1.0 - K / Q + K * K) / a0;
    }
    {
        const double f0 = 38.13547087602444;
        const double Q  = 0.5003270373238773;
        const double K  = std::tan (kPi * f0 / rate);
        const double a0 = 1.0 + K / Q + K * K;
        rlb.b0 = 1.0; rlb.b1 = -2.0; rlb.b2 = 1.0;
        rlb.a1 = 2.0 * (K * K - 1.0) / a0;
        rlb.a2 = (1.0 - K / Q + K * K) / a0;
    }
}

double LoudnessMeter::kWeightingPower (double f, double rate)
{
    BiquadCoeffs pre, rlb;
    designKWeighting (rate, pre, rlb);
    return pre.powerAt (f, rate) * rlb.powerAt (f, rate);
}

void LoudnessMeter::prepare (double sampleRate)
{
    fs = sampleRate;
    BiquadCoeffs pre, rlb;
    designKWeighting (fs, pre, rlb);
    preL.c = preR.c = pre;
    rlbL.c = rlbR.c = rlb;
    subLen = std::max (1, (int) std::lround (fs * 0.1));
    reset();
}

void LoudnessMeter::reset()
{
    preL.reset(); preR.reset(); rlbL.reset(); rlbR.reset();
    subCount = 0; subAcc = 0.0; numSubBlocks = 0;
    subBlocks.clear();
    blockEnergies.clear();
    stEnergies.clear();
    stHistory.clear();
    momentaryLufs = shortTermLufs = maxMomentaryLufs = maxShortTermLufs = kSilence;
}

void LoudnessMeter::process (const float* left, const float* right, int numSamples)
{
    for (int i = 0; i < numSamples; ++i)
    {
        const double l = rlbL.processD (preL.processD (left[i]));
        const double r = rlbR.processD (preR.processD (right[i]));
        subAcc += l * l + r * r;           // pesos de canal L/R = 1.0

        if (++subCount >= subLen)
        {
            const double e = subAcc / subLen;
            subAcc = 0.0; subCount = 0;
            ++numSubBlocks;

            subBlocks.push_back (e);
            if (subBlocks.size() > 30) subBlocks.pop_front();

            if (subBlocks.size() >= 4)
            {
                double m = 0.0;
                for (size_t k = subBlocks.size() - 4; k < subBlocks.size(); ++k) m += subBlocks[k];
                m *= 0.25;
                blockEnergies.push_back ((float) m);
                momentaryLufs = (float) energyToLufs (m);
                maxMomentaryLufs = std::max (maxMomentaryLufs, momentaryLufs);
            }

            if (subBlocks.size() >= 30)
            {
                const double s = std::accumulate (subBlocks.begin(), subBlocks.end(), 0.0) / 30.0;
                stEnergies.push_back ((float) s);
                shortTermLufs = (float) energyToLufs (s);
                maxShortTermLufs = std::max (maxShortTermLufs, shortTermLufs);
                stHistory.push_back (shortTermLufs);
            }
        }
    }
}

float LoudnessMeter::integrated() const
{
    const double absGate = std::pow (10.0, (-70.0 + 0.691) / 10.0);
    double sum = 0.0; size_t n = 0;
    for (float e : blockEnergies)
        if (e > absGate) { sum += e; ++n; }
    if (n == 0) return kSilence;

    const double relGate = (sum / (double) n) * std::pow (10.0, -10.0 / 10.0);
    double sum2 = 0.0; size_t n2 = 0;
    for (float e : blockEnergies)
        if (e > absGate && e > relGate) { sum2 += e; ++n2; }
    return n2 ? (float) energyToLufs (sum2 / (double) n2) : kSilence;
}

float LoudnessMeter::loudnessRange() const
{
    const double absGate = std::pow (10.0, (-70.0 + 0.691) / 10.0);
    std::vector<double> v;
    v.reserve (stEnergies.size());
    double sum = 0.0;
    for (float e : stEnergies)
        if (e > absGate) { v.push_back (e); sum += e; }
    if (v.size() < 2) return 0.0f;

    const double relGate = (sum / (double) v.size()) * std::pow (10.0, -20.0 / 10.0);
    std::vector<double> l;
    for (double e : v)
        if (e > relGate) l.push_back (energyToLufs (e));
    if (l.size() < 2) return 0.0f;
    std::sort (l.begin(), l.end());
    auto pct = [&] (double p) { return l[(size_t) std::lround (p * (double) (l.size() - 1))]; };
    return (float) (pct (0.95) - pct (0.10));
}
} // namespace mi
