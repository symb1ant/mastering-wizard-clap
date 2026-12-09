// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <complex>
#include <vector>

namespace mw::dsp
{
class Fft
{
public:
    explicit Fft (int order);

    int size() const noexcept { return n; }
    void forward (std::complex<double>* data) const noexcept;

private:
    int n;
    std::vector<int> bitReversed;
    std::vector<std::complex<double>> twiddles;
};
}
