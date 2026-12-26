#include "Analyzer.h"
#include <algorithm>

namespace mi
{
void Analyzer::prepare (double sampleRate)
{
    fs = sampleRate;
    lm.prepare (fs);
    tp.prepare (fs);
    spec.prepare (fs);

    // Banda 40–150 Hz, 4º orden por lado (Butterworth en cascada)
    lowHp1.c = BiquadCoeffs::highPass (fs, 40.0, 0.5412);
    lowHp2.c = BiquadCoeffs::highPass (fs, 40.0, 1.3066);
    lowLp1.c = BiquadCoeffs::lowPass  (fs, 150.0, 0.5412);
    lowLp2.c = BiquadCoeffs::lowPass  (fs, 150.0, 1.3066);

    curveFreqs = SpectralAnalyzer::defaultCurveFrequencies (120);
    reset();
}

void Analyzer::reset()
{
    lm.reset(); tp.reset(); spec.reset();
    lastSubBlock = 0; samplesProcessed = 0;
    rmsAcc = rmsCount = 0.0;
    tpWindow.clear(); psrSum = psrCount = 0.0;
    for (auto* b : { &lowHp1, &lowHp2, &lowLp1, &lowLp2 }) b->reset();
    lowPeak = lowAcc = 0.0; lowCount = 0;
    crestSum = crestCount = 0.0;
    focusEnergy = focusCount = 0.0;
}

bool Analyzer::acceptSpectralFrames() const
{
    if (config.focus == FocusMode::FullSong)
        return lm.momentary() > -60.0f || lm.subBlockCount() < 4;

    if (config.fixedDropThreshold > -1000.0f)
        return lm.hasShortTerm() ? lm.shortTerm() >= config.fixedDropThreshold
                                 : lm.momentary() >= config.fixedDropThreshold;

    // Umbral dinámico (tiempo real): relativo al máximo short-term visto hasta ahora.
    if (! lm.hasShortTerm())
        return lm.momentary() >= lm.maxMomentary() - config.dropRangeLU - 2.0f;
    return lm.shortTerm() >= lm.maxShortTerm() - config.dropRangeLU;
}

void Analyzer::process (const float* left, const float* right, int numSamples)
{
    int done = 0;
    const int chunk = std::max (32, lm.subBlockLength() / 4);
    while (done < numSamples)
    {
        const int len = std::min (chunk, numSamples - done);
        const float* l = left + done;
        const float* r = right + done;

        const bool accept = acceptSpectralFrames();
        lm.process (l, r, len);
        tp.process (l, r, len);
        spec.process (l, r, len, accept);

        for (int i = 0; i < len; ++i)
        {
            rmsAcc += 0.5 * ((double) l[i] * l[i] + (double) r[i] * r[i]);
            const double mid = 0.5 * ((double) l[i] + r[i]);
            const double y = lowLp2.processD (lowLp1.processD (lowHp2.processD (lowHp1.processD (mid))));
            lowPeak = std::max (lowPeak, std::abs (y));
            lowAcc += y * y;
            ++lowCount;
        }
        rmsCount += len;

        if (lm.subBlockCount() != lastSubBlock)
        {
            lastSubBlock = lm.subBlockCount();
            onSubBlock();
        }

        done += len;
    }
    samplesProcessed += numSamples;
}

void Analyzer::onSubBlock()
{
    tpWindow.push_back (tp.takeBlockPeak());
    if (tpWindow.size() > 30) tpWindow.pop_front();

    const bool inFocus = acceptSpectralFrames();

    if (lm.hasShortTerm() && lm.shortTerm() > -70.0f)
    {
        const double peak = *std::max_element (tpWindow.begin(), tpWindow.end());
        const double psr = ampToDb (peak) - lm.shortTerm();
        if (inFocus && lm.shortTerm() > lm.maxShortTerm() - 20.0f)
        {
            psrSum += psr; psrCount += 1.0;
        }
    }

    if (inFocus && lm.momentary() > -70.0f)
    {
        focusEnergy += std::pow (10.0, (lm.momentary() + 0.691) / 10.0);
        focusCount += 1.0;
    }

    if (lowCount > 0)
    {
        const double rms = std::sqrt (lowAcc / lowCount);
        if (inFocus && rms > 1.0e-4)   // > -80 dBFS
        {
            crestSum += ampToDb (lowPeak) - ampToDb (rms);
            crestCount += 1.0;
        }
        lowPeak = lowAcc = 0.0; lowCount = 0;
    }
}

AnalysisSnapshot Analyzer::makeSnapshot (bool includeLiveCurves) const
{
    AnalysisSnapshot s;
    s.sampleRate = fs;
    s.seconds = samplesProcessed / fs;
    s.analysedSeconds = spec.acceptedSeconds();

    auto& L = s.loud;
    L.integrated   = lm.integrated();
    L.shortTerm    = lm.shortTerm();
    L.momentary    = lm.momentary();
    L.maxShortTerm = lm.maxShortTerm();
    L.maxMomentary = lm.maxMomentary();
    L.lra          = lm.loudnessRange();
    L.truePeak     = tp.truePeakDb();
    L.samplePeak   = tp.samplePeakDb();
    L.rms          = rmsCount > 0 ? (float) toDb (rmsAcc / rmsCount) : -144.0f;
    L.psr          = psrCount > 0 ? (float) (psrSum / psrCount) : 0.0f;
    L.plr          = L.integrated > -100 ? L.truePeak - L.integrated : 0.0f;
    L.lowEndCrest  = crestCount > 0 ? (float) (crestSum / crestCount) : 0.0f;
    L.focusLoudness = focusCount > 0 ? (float) LoudnessMeter::energyToLufs (focusEnergy / focusCount) : -144.0f;

    auto spectrum = std::make_shared<BinSpectrum> (spec.integrated());
    s.valid = spectrum->valid();
    if (s.valid)
    {
        for (int k = 0; k < kNumBands; ++k)
        {
            const auto& e = bandEdges()[(size_t) k];
            s.bands[(size_t) k] = BandMetrics::fromSums (spectrum->sum (e.lo, e.hi), e.lo, e.hi);
        }
        s.overall = BandMetrics::fromSums (spectrum->sum (20.0, 20000.0), 20.0f, 20000.0f);
        s.spectralLoudness = spectrum->spectralLoudness();
        s.curveFreqs = curveFreqs;
        SpectralAnalyzer::makeCurve (*spectrum, curveFreqs, 1.0 / 6.0, &s.curveTotalDb, &s.curveMidDb, &s.curveSideDb);
    }
    if (includeLiveCurves && spec.live().valid())
    {
        if (s.curveFreqs.empty()) s.curveFreqs = curveFreqs;
        SpectralAnalyzer::makeCurve (spec.live(), curveFreqs, 1.0 / 6.0, &s.liveTotalDb, &s.liveMidDb, &s.liveSideDb);
    }
    s.stHistory = lm.shortTermHistory();
    s.spectrum = spectrum;
    return s;
}
} // namespace mi
