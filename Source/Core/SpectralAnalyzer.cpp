#include "SpectralAnalyzer.h"
#include "LoudnessMeter.h"
#include <algorithm>

namespace mi
{
void SpectralAnalyzer::prepare (double sampleRate)
{
    fs = sampleRate;
    // Resolución ~5.9 Hz (44.1/48 kHz) — imprescindible para separar sub y fundamental del kick.
    int order = 13;
    if (fs > 50000.0)  order = 14;
    if (fs > 100000.0) order = 15;
    fft.setOrder (order);
    n = 1 << order;
    hop = n / 2;

    window.resize ((size_t) n);
    double sumW2 = 0.0;
    for (int i = 0; i < n; ++i)
    {
        window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * i / n));
        sumW2 += (double) window[(size_t) i] * window[(size_t) i];
    }
    // Escala: un seno de amplitud A suma A²/2 (media cuadrática) en su banda.
    scale = 2.0 / ((double) n * sumW2);

    bufL.assign ((size_t) n, 0.0f);
    bufR.assign ((size_t) n, 0.0f);
    work.resize ((size_t) n);

    const size_t bins = (size_t) n / 2 + 1;
    for (auto* s : { &integ, &liveSpec })
    {
        s->sampleRate = fs;
        s->fftSize = n;
        s->binHz = fs / n;
        s->pl.assign (bins, 0.0); s->pr.assign (bins, 0.0); s->cr.assign (bins, 0.0);
        s->kw.resize (bins);
        for (size_t k = 0; k < bins; ++k)
            s->kw[k] = LoudnessMeter::kWeightingPower (std::max (1.0, (double) k * s->binHz), fs);
    }
    setLiveTimeConstant (0.6);
    reset();
}

void SpectralAnalyzer::reset()
{
    std::fill (bufL.begin(), bufL.end(), 0.0f);
    std::fill (bufR.begin(), bufR.end(), 0.0f);
    writePos = sinceLastFrame = filled = 0;
    for (auto* s : { &integ, &liveSpec })
    {
        std::fill (s->pl.begin(), s->pl.end(), 0.0);
        std::fill (s->pr.begin(), s->pr.end(), 0.0);
        std::fill (s->cr.begin(), s->cr.end(), 0.0);
        s->frames = 0.0;
    }
}

void SpectralAnalyzer::setLiveTimeConstant (double seconds)
{
    const double framesPerSecond = fs / hop;
    liveAlpha = 1.0 - std::exp (-1.0 / std::max (0.05, seconds * framesPerSecond));
}

void SpectralAnalyzer::process (const float* left, const float* right, int numSamples, bool accept)
{
    for (int i = 0; i < numSamples; ++i)
    {
        bufL[(size_t) writePos] = left[i];
        bufR[(size_t) writePos] = right[i];
        writePos = (writePos + 1) % n;
        filled = std::min (n, filled + 1);

        if (++sinceLastFrame >= hop && filled >= n)
        {
            sinceLastFrame = 0;
            processFrame (accept);
        }
    }
}

void SpectralAnalyzer::processFrame (bool accept)
{
    double energy = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const size_t src = (size_t) ((writePos + i) % n);
        const float w = window[(size_t) i];
        work[(size_t) i] = { bufL[src] * w, bufR[src] * w };
        energy += (double) bufL[src] * bufL[src] + (double) bufR[src] * bufR[src];
    }
    if (energy / n < 1.0e-10)      // silencio digital (< -100 dBFS): no se acumula
        return;

    fft.forward (work.data());

    const size_t bins = (size_t) n / 2 + 1;
    const bool firstLive = liveSpec.frames <= 0.0;
    for (size_t k = 0; k < bins; ++k)
    {
        const auto z  = work[k];
        const auto zc = std::conj (work[(k == 0) ? 0 : (size_t) n - k]);
        const std::complex<float> xl = (z + zc) * 0.5f;
        const std::complex<float> xr = (z - zc) * std::complex<float> (0.0f, -0.5f);

        const double factor = (k == 0 || k == bins - 1) ? scale * 0.5 : scale;
        const double pl = std::norm (xl) * factor;
        const double pr = std::norm (xr) * factor;
        const double cr = ((double) xl.real() * xr.real() + (double) xl.imag() * xr.imag()) * factor;

        if (accept)
        {
            integ.pl[k] += pl; integ.pr[k] += pr; integ.cr[k] += cr;
        }
        if (firstLive)
        {
            liveSpec.pl[k] = pl; liveSpec.pr[k] = pr; liveSpec.cr[k] = cr;
        }
        else
        {
            liveSpec.pl[k] += liveAlpha * (pl - liveSpec.pl[k]);
            liveSpec.pr[k] += liveAlpha * (pr - liveSpec.pr[k]);
            liveSpec.cr[k] += liveAlpha * (cr - liveSpec.cr[k]);
        }
    }
    if (accept) integ.frames += 1.0;
    liveSpec.frames = 1.0;
}

std::vector<float> SpectralAnalyzer::defaultCurveFrequencies (int numPoints)
{
    std::vector<float> f ((size_t) numPoints);
    const double lo = std::log (20.0), hi = std::log (20000.0);
    for (int i = 0; i < numPoints; ++i)
        f[(size_t) i] = (float) std::exp (lo + (hi - lo) * i / (numPoints - 1));
    return f;
}

void SpectralAnalyzer::makeCurve (const BinSpectrum& s, const std::vector<float>& freqs, double octaveFraction,
                                  std::vector<float>* totalDb, std::vector<float>* midDb, std::vector<float>* sideDb)
{
    const double half = std::pow (2.0, octaveFraction * 0.5);
    for (auto* v : { totalDb, midDb, sideDb })
        if (v) v->assign (freqs.size(), -150.0f);
    if (! s.valid()) return;

    for (size_t i = 0; i < freqs.size(); ++i)
    {
        const auto sums = s.sum (freqs[i] / half, freqs[i] * half);
        if (totalDb) (*totalDb)[i] = (float) toDb (sums.total());
        if (midDb)   (*midDb)[i]   = (float) toDb (sums.mid());
        if (sideDb)  (*sideDb)[i]  = (float) toDb (sums.side());
    }
}
} // namespace mi
