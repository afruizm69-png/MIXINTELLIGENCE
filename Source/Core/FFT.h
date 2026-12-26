#pragma once
// FFT radix-2 iterativa, sin dependencias. Se usa empaquetando L + jR en una
// sola FFT compleja para obtener ambos espectros estéreo con una transformada.
#include <vector>
#include <complex>
#include <cmath>
#include "MIBands.h"

namespace mi
{
class FFT
{
public:
    explicit FFT (int order = 13) { setOrder (order); }

    void setOrder (int order)
    {
        n = 1 << order;
        twiddle.resize ((size_t) n / 2);
        for (int i = 0; i < n / 2; ++i)
            twiddle[(size_t) i] = std::polar (1.0f, (float) (-2.0 * kPi * i / n));

        bitrev.resize ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            int r = 0;
            for (int b = 0; b < order; ++b)
                if (i & (1 << b)) r |= 1 << (order - 1 - b);
            bitrev[(size_t) i] = r;
        }
    }

    int size() const noexcept { return n; }

    /** Transformada directa in-place. */
    void forward (std::complex<float>* data) const noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const int j = bitrev[(size_t) i];
            if (j > i) std::swap (data[i], data[j]);
        }

        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len >> 1;
            const int step = n / len;
            for (int i = 0; i < n; i += len)
            {
                for (int k = 0; k < half; ++k)
                {
                    const auto w = twiddle[(size_t) (k * step)];
                    const auto u = data[i + k];
                    const auto v = data[i + k + half] * w;
                    data[i + k]        = u + v;
                    data[i + k + half] = u - v;
                }
            }
        }
    }

private:
    int n = 0;
    std::vector<std::complex<float>> twiddle;
    std::vector<int> bitrev;
};
} // namespace mi
