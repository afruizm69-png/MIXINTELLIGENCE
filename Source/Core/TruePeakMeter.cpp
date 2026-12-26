#include "TruePeakMeter.h"
#include <algorithm>

namespace mi
{
namespace
{
    double besselI0 (double x)
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 50; ++k)
        {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
            if (term < 1e-12 * sum) break;
        }
        return sum;
    }
}

void TruePeakMeter::prepare (double sampleRate)
{
    factor = sampleRate <= 50000.0 ? 4 : (sampleRate <= 100000.0 ? 2 : 1);

    const int total = factor * kTapsPerPhase;
    const double centre = (total - 1) * 0.5;
    const double beta = 7.0;
    std::vector<double> h ((size_t) total);
    for (int n = 0; n < total; ++n)
    {
        const double t = (n - centre) / factor;
        const double sinc = std::abs (t) < 1e-12 ? 1.0 : std::sin (kPi * t) / (kPi * t);
        const double r = (n - centre) / centre;
        const double win = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / besselI0 (beta);
        h[(size_t) n] = sinc * win;
    }

    phases.assign ((size_t) factor, {});
    for (int p = 0; p < factor; ++p)
    {
        double sum = 0.0;
        for (int k = 0; k < kTapsPerPhase; ++k)
        {
            phases[(size_t) p][(size_t) k] = h[(size_t) (k * factor + p)];
            sum += phases[(size_t) p][(size_t) k];
        }
        for (auto& c : phases[(size_t) p]) c /= sum;   // ganancia DC = 1 en cada fase
    }
    reset();
}

void TruePeakMeter::reset()
{
    histL.fill (0.0); histR.fill (0.0);
    histPos = 0;
    maxTp = maxSp = blockTp = 0.0;
}

double TruePeakMeter::runPhases (const std::array<double, kTapsPerPhase>& hist) const noexcept
{
    double peak = 0.0;
    for (const auto& ph : phases)
    {
        double y = 0.0;
        int idx = histPos;
        for (int k = 0; k < kTapsPerPhase; ++k)
        {
            y += ph[(size_t) k] * hist[(size_t) idx];
            idx = (idx == 0) ? kTapsPerPhase - 1 : idx - 1;
        }
        peak = std::max (peak, std::abs (y));
    }
    return peak;
}

void TruePeakMeter::process (const float* left, const float* right, int numSamples)
{
    for (int i = 0; i < numSamples; ++i)
    {
        histPos = (histPos + 1) % kTapsPerPhase;
        histL[(size_t) histPos] = left[i];
        histR[(size_t) histPos] = right[i];

        maxSp = std::max ({ maxSp, (double) std::abs (left[i]), (double) std::abs (right[i]) });

        const double p = std::max ({ runPhases (histL), runPhases (histR),
                                     (double) std::abs (left[i]), (double) std::abs (right[i]) });
        maxTp = std::max (maxTp, p);
        blockTp = std::max (blockTp, p);
    }
}
} // namespace mi
