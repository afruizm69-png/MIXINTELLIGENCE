#include "CorrectionProcessor.h"
#include <algorithm>

namespace mi
{
BiquadCoeffs CorrectionProcessor::bandFilter (int band, float gainDb, double rate)
{
    const auto& e = bandEdges()[(size_t) band];
    if (band == 0)              return BiquadCoeffs::lowShelf  (rate, e.hi, 0.707, gainDb);
    if (band == kNumBands - 1)  return BiquadCoeffs::highShelf (rate, std::min ((double) e.lo, rate * 0.45), 0.707, gainDb);
    return BiquadCoeffs::peak (rate, bandCenter (band), bandQ (band), gainDb);
}

double CorrectionProcessor::responseDb (const std::array<float, kNumBands>& g, double f, double rate)
{
    double db = 0.0;
    for (int k = 0; k < kNumBands; ++k)
        if (std::abs (g[(size_t) k]) > 1.0e-4f)
            db += bandFilter (k, g[(size_t) k], rate).magnitudeDbAt (f, rate);
    return db;
}

std::array<float, kNumBands> CorrectionProcessor::fitGains (const std::array<float, kNumBands>& targets, double rate)
{
    std::array<float, kNumBands> g = targets;
    bool any = false;
    for (float t : targets) any |= std::abs (t) > 1.0e-3f;
    if (! any) return g;

    for (int it = 0; it < 16; ++it)
    {
        float maxErr = 0.0f;
        std::array<float, kNumBands> err {};
        for (int k = 0; k < kNumBands; ++k)
        {
            const float f = std::min (bandCenter (k), (float) (rate * 0.45));
            err[(size_t) k] = targets[(size_t) k] - (float) responseDb (g, f, rate);
            maxErr = std::max (maxErr, std::abs (err[(size_t) k]));
        }
        if (maxErr < 0.02f) break;
        for (int k = 0; k < kNumBands; ++k)
            g[(size_t) k] = std::clamp (g[(size_t) k] + 0.7f * err[(size_t) k], -18.0f, 18.0f);
    }
    return g;
}

void CorrectionProcessor::prepare (double sampleRate)
{
    fs = sampleRate;
    reset();
}

void CorrectionProcessor::reset()
{
    for (auto& b : midF) b.reset();
    for (auto& b : sideF) b.reset();
    monoHp1.reset(); monoHp2.reset();
    curMid = targetMid; curSide = targetSide;
    curMono = targetMono; curBalance = targetBalance; curOut = targetOut; curEnable = targetEnable;
    curMonoHz = 0;   // fuerza recálculo
    dirty = true;
    updateCoefficients();
}

void CorrectionProcessor::setSettings (const CorrectionSettings& s, float amount01, bool en)
{
    std::array<float, kNumBands> reqMid {}, reqSide {};
    for (int k = 0; k < kNumBands; ++k)
    {
        reqMid[(size_t) k]  = s.midGainDb[(size_t) k]  * amount01;
        reqSide[(size_t) k] = s.sideGainDb[(size_t) k] * amount01;
    }
    if (reqMid != lastReqMid)   { lastReqMid = reqMid;   targetMid  = fitGains (reqMid, fs);  dirty = true; }
    if (reqSide != lastReqSide) { lastReqSide = reqSide; targetSide = fitGains (reqSide, fs); dirty = true; }

    targetMono    = s.bassMonoOn ? 1.0f : 0.0f;
    bassMonoHz    = std::clamp (s.bassMonoHz, 20.0f, 500.0f);
    targetBalance = s.balanceDb * amount01;
    targetOut     = s.outputGainDb;
    enabled       = en;
    targetEnable  = en ? 1.0f : 0.0f;
}

void CorrectionProcessor::updateCoefficients() noexcept
{
    for (int k = 0; k < kNumBands; ++k)
    {
        midF[(size_t) k].c  = bandFilter (k, curMid[(size_t) k], fs);
        sideF[(size_t) k].c = bandFilter (k, curSide[(size_t) k], fs);
    }
    if (std::abs (curMonoHz - bassMonoHz) > 0.01f)
    {
        curMonoHz = bassMonoHz;
        // Linkwitz-Riley 24 dB/oct (dos Butterworth de 2º orden)
        monoHp1.c = BiquadCoeffs::highPass (fs, curMonoHz, 0.70710678);
        monoHp2.c = BiquadCoeffs::highPass (fs, curMonoHz, 0.70710678);
    }
}

void CorrectionProcessor::process (float* left, float* right, int numSamples) noexcept
{
    constexpr int kSub = 32;
    const float a = 1.0f - std::exp (-1.0f * kSub / (0.03f * (float) fs));   // ~30 ms

    for (int start = 0; start < numSamples; start += kSub)
    {
        const int len = std::min (kSub, numSamples - start);

        bool changed = dirty || std::abs (curMonoHz - bassMonoHz) > 0.01f;
        for (int k = 0; k < kNumBands; ++k)
        {
            auto step = [&] (float& c, float t)
            {
                if (std::abs (t - c) > 0.005f) { c += a * (t - c); changed = true; }
                else if (c != t) { c = t; changed = true; }
            };
            step (curMid[(size_t) k], targetMid[(size_t) k]);
            step (curSide[(size_t) k], targetSide[(size_t) k]);
        }
        if (changed) { updateCoefficients(); dirty = false; }

        const float mono0 = curMono, bal0 = curBalance, out0 = curOut, en0 = curEnable;
        curMono    += a * (targetMono - curMono);
        curBalance += a * (targetBalance - curBalance);
        curOut     += a * (targetOut - curOut);
        curEnable  += a * (targetEnable - curEnable);
        if (std::abs (curEnable - targetEnable) < 1.0e-4f) curEnable = targetEnable;
        if (std::abs (curMono - targetMono) < 1.0e-4f) curMono = targetMono;

        // Ganancias lineales al principio y final del sub-bloque; interpolación lineal entre ambas.
        const float gl0 = (float) dbToAmp (out0 - 0.5 * bal0),       gr0 = (float) dbToAmp (out0 + 0.5 * bal0);
        const float gl1 = (float) dbToAmp (curOut - 0.5 * curBalance), gr1 = (float) dbToAmp (curOut + 0.5 * curBalance);

        const float inv = 1.0f / (float) len;
        for (int i = 0; i < len; ++i)
        {
            const float t = (float) (i + 1) * inv;
            const float mono = mono0 + (curMono - mono0) * t;
            const float gl   = gl0 + (gl1 - gl0) * t;
            const float gr   = gr0 + (gr1 - gr0) * t;
            const float en   = en0 + (curEnable - en0) * t;

            const int idx = start + i;
            const float dl = left[idx], dr = right[idx];

            double m = 0.5 * ((double) dl + dr);
            double s = 0.5 * ((double) dl - dr);
            for (auto& f : midF)  m = f.processD (m);
            for (auto& f : sideF) s = f.processD (s);
            const double sHp = monoHp2.processD (monoHp1.processD (s));
            s += (sHp - s) * mono;

            const float wl = (float) (m + s) * gl;
            const float wr = (float) (m - s) * gr;

            left[idx]  = dl + (wl - dl) * en;
            right[idx] = dr + (wr - dr) * en;
        }
    }
}
} // namespace mi
