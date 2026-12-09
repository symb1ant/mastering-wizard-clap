// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dsp/Fft.h"

#include <cmath>
#include <numbers>
#include <utility>

namespace mw::dsp
{
Fft::Fft (int order)
    : n (1 << order),
      bitReversed (static_cast<size_t> (n)),
      twiddles (static_cast<size_t> (n / 2))
{
    for (int i = 0; i < n; ++i)
    {
        int reversed = 0;
        for (int b = 0; b < order; ++b)
            reversed |= ((i >> b) & 1) << (order - 1 - b);
        bitReversed[static_cast<size_t> (i)] = reversed;
    }

    for (int k = 0; k < n / 2; ++k)
        twiddles[static_cast<size_t> (k)] = std::polar (1.0, -2.0 * std::numbers::pi * k / n);
}

void Fft::forward (std::complex<double>* data) const noexcept
{
    for (int i = 0; i < n; ++i)
    {
        const auto j = bitReversed[static_cast<size_t> (i)];
        if (i < j)
            std::swap (data[i], data[j]);
    }

    for (int length = 2; length <= n; length <<= 1)
    {
        const int half = length / 2;
        const int stride = n / length;
        for (int start = 0; start < n; start += length)
        {
            for (int k = 0; k < half; ++k)
            {
                const auto t = twiddles[static_cast<size_t> (k * stride)] * data[start + k + half];
                data[start + k + half] = data[start + k] - t;
                data[start + k] += t;
            }
        }
    }
}
}
