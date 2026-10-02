#include "ReceiverField.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace fr {
namespace {
constexpr double pi = 3.141592653589793238462643383279502884;
constexpr int designBins = 4096;

// This general transform is used only while designing a target. Audio uses the
// fixed-size transform with precomputed twiddles and bit reversal below.
template <std::size_t N>
void designTransform (std::array<std::complex<double>, N>& values, bool inverse)
{
    for (std::size_t i = 1, j = 0; i < N; ++i)
    {
        std::size_t bit = N >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (values[i], values[j]);
    }
    for (std::size_t length = 2; length <= N; length <<= 1)
    {
        const auto step = std::polar (1.0, (inverse ? 2.0 : -2.0) * pi / double (length));
        for (std::size_t first = 0; first < N; first += length)
        {
            std::complex<double> weight (1.0, 0.0);
            for (std::size_t j = 0; j < length / 2; ++j)
            {
                const auto a = values[first + j];
                const auto b = weight * values[first + j + length / 2];
                values[first + j] = a + b;
                values[first + j + length / 2] = a - b;
                weight *= step;
            }
        }
    }
    if (inverse)
        for (auto& value : values) value /= double (N);
}

double besselI0 (double x) noexcept
{
    const double quarterSquare = x * x * 0.25;
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 64; ++k)
    {
        term *= quarterSquare / double (k * k);
        sum += term;
        if (term < sum * 1.0e-17) break;
    }
    return sum;
}

bool validSampleRate (double sampleRate) noexcept
{
    return std::isfinite (sampleRate)
        && sampleRate >= ReceiverField::kMinSampleRate
        && sampleRate <= ReceiverField::kMaxSampleRate;
}
} // namespace

double ReceiverField::betaFromAngularMoment (double mu) noexcept
{
    return std::isfinite (mu) ? std::clamp (7.5 * (mu - 1.0 / 3.0), -1.0, 2.0) : 0.0;
}

double ReceiverField::coherence (double frequencyHz, double spacingMetres,
                                 double speedOfSound, double beta) noexcept
{
    if (! std::isfinite (frequencyHz) || ! std::isfinite (spacingMetres)
        || ! std::isfinite (speedOfSound) || speedOfSound <= 0.0 || ! std::isfinite (beta))
        return 1.0;
    const double x = 2.0 * pi * frequencyHz * spacingMetres / speedOfSound;
    const double x2 = x * x;
    double sinc, j2;
    // Avoid cancellation in the spherical Bessel expression near DC.
    if (std::abs (x) < 0.05)
    {
        sinc = 1.0 + x2 * (-1.0 / 6.0 + x2 * (1.0 / 120.0
                             + x2 * (-1.0 / 5040.0 + x2 / 362880.0)));
        j2 = x2 * (1.0 / 15.0 + x2 * (-1.0 / 210.0
                             + x2 * (1.0 / 7560.0 - x2 / 498960.0)));
    }
    else
    {
        sinc = std::sin (x) / x;
        j2 = (3.0 / x2 - 1.0) * sinc - 3.0 * std::cos (x) / x2;
    }
    return std::clamp (sinc - std::clamp (beta, -1.0, 2.0) * j2, -1.0, 1.0);
}

ReceiverField::Coefficients ReceiverField::buildCoefficients (double sampleRate,
                                                            double spacingMetres,
                                                            double speedOfSound,
                                                            double q, double beta)
{
    Coefficients result;
    if (! validSampleRate (sampleRate) || ! std::isfinite (spacingMetres)
        || spacingMetres < 0.0 || ! std::isfinite (speedOfSound) || speedOfSound <= 0.0
        || ! std::isfinite (q) || q < 0.0 || q > 8.0 || ! std::isfinite (beta))
        return result;
    result.sampleRate = sampleRate;
    result.spacingMetres = spacingMetres;
    result.speedOfSound = speedOfSound;
    result.q = q;
    result.beta = std::clamp (beta, -1.0, 2.0);
    result.delay = int (std::ceil (544.0 * sampleRate / 48000.0));
    result.taps = 2 * result.delay + 1;
    result.tailPartitions = (result.taps - kPartition + kPartition - 1) / kPartition;

    std::array<std::complex<double>, 2 * designBins> spectrum;
    std::array<double, kMaxTaps> window {};
    const double i0 = besselI0 (8.0);
    double windowSum = 0.0;
    for (int i = 0; i < result.taps; ++i)
    {
        const double z = double (i - result.delay) / double (result.delay + 1);
        window[std::size_t (i)] = besselI0 (8.0 * std::sqrt (std::max (0.0, 1.0 - z * z))) / i0;
        windowSum += window[std::size_t (i)];
    }
    for (int basis = 0; basis < 2; ++basis)
    {
        for (int k = 0; k <= designBins; ++k)
        {
            const double frequency = sampleRate * double (k) / (2.0 * designBins);
            const double rho = coherence (frequency, spacingMetres, speedOfSound, result.beta);
            const double gain = std::sqrt (std::max (0.0, basis == 0 ? 1.0 + q * q * rho : 1.0 - rho));
            spectrum[std::size_t (k)] = gain;
            if (k > 0 && k < designBins) spectrum[std::size_t (2 * designBins - k)] = gain;
        }
        designTransform (spectrum, true);
        auto& kernel = basis == 0 ? result.mid : result.side;
        double sum = 0.0;
        for (int i = 0; i < result.taps; ++i)
        {
            const int n = i - result.delay;
            kernel[std::size_t (i)] = spectrum[std::size_t (std::abs (n))].real() * window[std::size_t (i)];
            sum += kernel[std::size_t (i)];
        }
        if (basis == 0)
        {
            const double scale = std::sqrt (1.0 + q * q) / sum;
            for (int i = 0; i < result.taps; ++i) kernel[std::size_t (i)] *= scale;
        }
        else
            for (int i = 0; i < result.taps; ++i)
                kernel[std::size_t (i)] -= sum * window[std::size_t (i)] / windowSum;

        auto& partitions = basis == 0 ? result.midTail : result.sideTail;
        for (int p = 0; p < result.tailPartitions; ++p)
        {
            auto& partition = partitions[std::size_t (p)];
            for (int j = 0; j < kPartition; ++j)
            {
                const int index = (p + 1) * kPartition + j;
                partition[std::size_t (j)] = index < result.taps ? kernel[std::size_t (index)] : 0.0;
            }
            designTransform (partition, false);
        }
    }
    result.valid = true;
    return result;
}

bool ReceiverField::compatible (const Coefficients& target) const noexcept
{
    return prepared_ && target.valid && target.sampleRate == sampleRate_
        && target.delay == delay_ && target.taps == 2 * delay_ + 1
        && target.tailPartitions == (target.taps - kPartition + kPartition - 1) / kPartition;
}

bool ReceiverField::prepare (double sampleRate, const Coefficients& initial) noexcept
{
    // Preparation is explicitly serialized against processing and publication.
    prepared_ = false;
    if (! validSampleRate (sampleRate) || ! initial.valid || initial.sampleRate != sampleRate
        || initial.delay != int (std::ceil (544.0 * sampleRate / 48000.0))
        || initial.taps != 2 * initial.delay + 1
        || initial.tailPartitions != (initial.taps - kPartition + kPartition - 1) / kPartition)
        return false;
    sampleRate_ = sampleRate;
    delay_ = initial.delay;
    fadeSamples_ = std::max (2, int (std::ceil (0.020 * sampleRate)));
    pending_.store (-1, std::memory_order_relaxed);
    for (auto& slot : slots_) slot.occupied.store (false, std::memory_order_relaxed);
    slots_[0].coefficients = initial;
    slots_[0].occupied.store (true, std::memory_order_relaxed);
    active_ = 0;
    next_ = -1;
    waiting_ = -1;
    maximumGeometryGeneration_ = std::numeric_limits<std::uint64_t>::max();
    fadePosition_ = 0;
    const float fs = float (std::max (22050.0, sampleRate));
    constexpr float oldMs[] { 1.37f, 2.91f, 6.40f, 2.23f, 4.61f, 9.10f };
    erMeanSamples_ = 0.0;
    for (float ms : oldMs)
        erMeanSamples_ += 0.5 * std::clamp (int (std::lround (ms * 0.001f * fs)), 3, 1022);
    for (int k = 0; k < kPartition; ++k)
        twiddles_[std::size_t (k)] = std::polar (1.0, -2.0 * pi * double (k) / kFftSize);
    for (unsigned k = 0; k < kFftSize; ++k)
    {
        unsigned reversed = 0;
        for (unsigned value = k, bit = 1; bit < kFftSize; bit <<= 1, value >>= 1)
            reversed = (reversed << 1) | (value & 1u);
        bitReverse_[k] = reversed;
    }
    clearHistory();
    prepared_ = true;
    return true;
}

bool ReceiverField::prepare (double sampleRate)
{
    const auto coefficients = buildCoefficients (sampleRate);
    return prepare (sampleRate, coefficients);
}

void ReceiverField::clearHistory() noexcept
{
    erLeft_.fill (0.0); erRight_.fill (0.0);
    earlyDelayLeft_.fill (0.0f); earlyDelayRight_.fill (0.0f);
    erWrite_ = earlyWrite_ = 0;
    erAmount_ = 0.0;
    midInput_.fill (0.0); sideInput_.fill (0.0);
    for (auto& spectrum : midHistory_) spectrum.fill ({});
    for (auto& spectrum : sideHistory_) spectrum.fill ({});
    inputWrite_ = partitionPosition_ = 0;
    historyWrite_ = -1;
    activeTail_ = {};
    nextTail_ = {};
}

void ReceiverField::reset() noexcept
{
    if (! prepared_) return;
    if (next_ >= 0)
    {
        slots_[std::size_t (active_)].occupied.store (false, std::memory_order_release);
        active_ = next_;
        next_ = -1;
    }
    const int pending = pending_.exchange (-1, std::memory_order_acq_rel);
    if (pending >= 0)
    {
        if (waiting_ >= 0) slots_[std::size_t (waiting_)].occupied.store (false, std::memory_order_release);
        waiting_ = pending;
    }
    if (waiting_ >= 0 && slots_[std::size_t (waiting_)].coefficients.geometryGeneration <= maximumGeometryGeneration_)
    {
        slots_[std::size_t (active_)].occupied.store (false, std::memory_order_release);
        active_ = waiting_;
        waiting_ = -1;
    }
    fadePosition_ = 0;
    clearHistory();
}

bool ReceiverField::publish (const Coefficients& target) noexcept
{
    if (! compatible (target)) return false;
    for (int index = 0; index < kCoefficientSlots; ++index)
    {
        bool unused = false;
        if (! slots_[std::size_t (index)].occupied.compare_exchange_strong (
                unused, true, std::memory_order_acquire, std::memory_order_relaxed))
            continue;
        slots_[std::size_t (index)].coefficients = target;
        // The exchange transfers ownership of a complete immutable target.
        // Whoever removes a pending index is its sole owner: audio, or this
        // publisher replacing an unconsumed target. There is no reader retry.
        const int previous = pending_.exchange (index, std::memory_order_acq_rel);
        if (previous >= 0)
            slots_[std::size_t (previous)].occupied.store (false, std::memory_order_release);
        return true;
    }
    return false;
}

void ReceiverField::processEarly (float* left, float* right, int samples, float amount) noexcept
{
    if (! prepared_ || left == nullptr || right == nullptr || samples <= 0) return;
    const double target = std::isfinite (amount) ? std::clamp (double (amount), 0.0, 1.0) : 0.0;
    constexpr double c = -0.36 * 0.42 * 0.48;
    for (int i = 0; i < samples; ++i)
    {
        erAmount_ += 0.012 * (target - erAmount_);
        const double dry = 1.0 - erAmount_;
        const double power = dry * dry + erAmount_ * erAmount_ + 2.0 * erAmount_ * dry * c;
        const double gain = std::sqrt (power);
        const double direct = dry + erAmount_ * c;
        const double g = std::clamp (-direct / gain, -0.999999, 0.999999);
        const int apDelay = std::clamp (int (std::floor (erAmount_ * erAmount_ * erMeanSamples_ / power)), 1, 4094);
        const int read = (erWrite_ - apDelay) & 4095;
        const double yLeft = -g * left[i] + erLeft_[std::size_t (read)];
        const double yRight = -g * right[i] + erRight_[std::size_t (read)];
        erLeft_[std::size_t (erWrite_)] = left[i] + g * yLeft;
        erRight_[std::size_t (erWrite_)] = right[i] + g * yRight;
        erWrite_ = (erWrite_ + 1) & 4095;
        // Retain the two float roundings of the selected experimental render.
        const float apLeft = float (yLeft), apRight = float (yRight);
        earlyDelayLeft_[std::size_t (earlyWrite_)] = float (apLeft * gain);
        earlyDelayRight_[std::size_t (earlyWrite_)] = float (apRight * gain);
        earlyWrite_ = earlyWrite_ == delay_ ? 0 : earlyWrite_ + 1;
        left[i] = earlyDelayLeft_[std::size_t (earlyWrite_)];
        right[i] = earlyDelayRight_[std::size_t (earlyWrite_)];
    }
}

void ReceiverField::transform (Spectrum& values, bool inverse) const noexcept
{
    for (unsigned i = 0; i < kFftSize; ++i)
        if (i < bitReverse_[i]) std::swap (values[i], values[bitReverse_[i]]);
    for (int length = 2; length <= kFftSize; length <<= 1)
        for (int first = 0; first < kFftSize; first += length)
            for (int j = 0; j < length / 2; ++j)
            {
                const auto twiddle = twiddles_[std::size_t (j * kFftSize / length)];
                const auto a = values[std::size_t (first + j)];
                const auto b = (inverse ? std::conj (twiddle) : twiddle)
                             * values[std::size_t (first + j + length / 2)];
                values[std::size_t (first + j)] = a + b;
                values[std::size_t (first + j + length / 2)] = a - b;
            }
    if (inverse)
        for (auto& value : values) value /= double (kFftSize);
}

void ReceiverField::makeInputSpectrum() noexcept
{
    historyWrite_ = (historyWrite_ + 1) % kMaxTailPartitions;
    auto& mid = midHistory_[std::size_t (historyWrite_)];
    auto& side = sideHistory_[std::size_t (historyWrite_)];
    for (int j = 0; j < kFftSize; ++j)
    {
        const int index = (inputWrite_ + j) & (kFftSize - 1);
        mid[std::size_t (j)] = midInput_[std::size_t (index)];
        side[std::size_t (j)] = sideInput_[std::size_t (index)];
    }
    transform (mid, false);
    transform (side, false);
}

void ReceiverField::computeTail (const Coefficients& coefficients, TailOutput& output) noexcept
{
    if (historyWrite_ < 0)
    {
        output = {};
        return;
    }
    scratchMid_.fill ({}); scratchSide_.fill ({});
    for (int p = 0; p < coefficients.tailPartitions; ++p)
    {
        const int history = (historyWrite_ - p + kMaxTailPartitions) % kMaxTailPartitions;
        const auto& inputMid = midHistory_[std::size_t (history)];
        const auto& inputSide = sideHistory_[std::size_t (history)];
        const auto& kernelMid = coefficients.midTail[std::size_t (p)];
        const auto& kernelSide = coefficients.sideTail[std::size_t (p)];
        for (int k = 0; k < kFftSize; ++k)
        {
            scratchMid_[std::size_t (k)] += inputMid[std::size_t (k)] * kernelMid[std::size_t (k)];
            scratchSide_[std::size_t (k)] += inputSide[std::size_t (k)] * kernelSide[std::size_t (k)];
        }
    }
    transform (scratchMid_, true); transform (scratchSide_, true);
    for (int j = 0; j < kPartition; ++j)
    {
        output.mid[std::size_t (j)] = scratchMid_[std::size_t (j + kPartition)].real();
        output.side[std::size_t (j)] = scratchSide_[std::size_t (j + kPartition)].real();
    }
}

void ReceiverField::beginPartition() noexcept
{
    if (next_ < 0)
    {
        const int pending = pending_.exchange (-1, std::memory_order_acq_rel);
        if (pending >= 0)
        {
            if (waiting_ >= 0) slots_[std::size_t (waiting_)].occupied.store (false, std::memory_order_release);
            waiting_ = pending;
        }
        if (waiting_ >= 0 && slots_[std::size_t (waiting_)].coefficients.geometryGeneration <= maximumGeometryGeneration_)
        {
            next_ = waiting_;
            waiting_ = -1;
            fadePosition_ = 0;
        }
    }
    computeTail (slots_[std::size_t (active_)].coefficients, activeTail_);
    if (next_ >= 0) computeTail (slots_[std::size_t (next_)].coefficients, nextTail_);
}

void ReceiverField::headOutput (const Coefficients& coefficients, double& mid, double& side) const noexcept
{
    mid = side = 0.0;
    for (int k = 0; k < kPartition; ++k)
    {
        const int read = (inputWrite_ - 1 - k) & (kFftSize - 1);
        mid += midInput_[std::size_t (read)] * coefficients.mid[std::size_t (k)];
        side += sideInput_[std::size_t (read)] * coefficients.side[std::size_t (k)];
    }
}

void ReceiverField::processLate (float* left, float* right, int samples) noexcept
{
    if (! prepared_ || left == nullptr || right == nullptr || samples <= 0) return;
    for (int i = 0; i < samples; ++i)
    {
        if (partitionPosition_ == 0) beginPartition();
        midInput_[std::size_t (inputWrite_)] = 0.5 * (double (left[i]) + right[i]);
        sideInput_[std::size_t (inputWrite_)] = 0.5 * (double (left[i]) - right[i]);
        inputWrite_ = (inputWrite_ + 1) & (kFftSize - 1);
        double mid, side;
        headOutput (slots_[std::size_t (active_)].coefficients, mid, side);
        mid += activeTail_.mid[std::size_t (partitionPosition_)];
        side += activeTail_.side[std::size_t (partitionPosition_)];
        if (next_ >= 0)
        {
            double targetMid, targetSide;
            headOutput (slots_[std::size_t (next_)].coefficients, targetMid, targetSide);
            targetMid += nextTail_.mid[std::size_t (partitionPosition_)];
            targetSide += nextTail_.side[std::size_t (partitionPosition_)];
            const double x = double (fadePosition_) / double (fadeSamples_ - 1);
            const double weight = x * x * (3.0 - 2.0 * x);
            mid += weight * (targetMid - mid);
            side += weight * (targetSide - side);
            if (++fadePosition_ >= fadeSamples_)
            {
                slots_[std::size_t (active_)].occupied.store (false, std::memory_order_release);
                active_ = next_;
                next_ = -1;
                activeTail_ = nextTail_;
            }
        }
        left[i] = float (mid + side);
        right[i] = float (mid - side);
        if (++partitionPosition_ == kPartition)
        {
            makeInputSpectrum();
            partitionPosition_ = 0;
        }
    }
}

std::uint64_t ReceiverField::audioGeometryGeneration() const noexcept
{
    const int target = next_ >= 0 ? next_ : active_;
    return target >= 0 ? slots_[std::size_t (target)].coefficients.geometryGeneration : 0;
}

static_assert (std::atomic<bool>::is_always_lock_free && std::atomic<int>::is_always_lock_free,
               "ReceiverField publication requires lock-free scalar atomics");

} // namespace fr
