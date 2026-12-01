#include "PitchDetector.h"
#include <algorithm>
#include <vector>

namespace veltha::pitch
{
namespace
{
    struct FrameResult { float tau = 0.0f; float aperiodicity = 1.0f; };

    FrameResult yinFrame (const float* x, int window, int tauMin, int tauMax, std::vector<float>& d)
    {
        d.assign ((size_t) tauMax + 1, 0.0f);

        for (int tau = 1; tau <= tauMax; ++tau)
        {
            float sum = 0.0f;
            for (int j = 0; j < window; ++j)
            {
                const float diff = x[j] - x[j + tau];
                sum += diff * diff;
            }
            d[(size_t) tau] = sum;
        }

        // cumulative mean normalised difference
        d[0] = 1.0f;
        float running = 0.0f;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            running += d[(size_t) tau];
            d[(size_t) tau] = running > 0.0f ? d[(size_t) tau] * (float) tau / running : 1.0f;
        }

        constexpr float threshold = 0.15f;
        int best = -1;

        for (int tau = tauMin; tau <= tauMax; ++tau)
        {
            if (d[(size_t) tau] < threshold)
            {
                while (tau + 1 <= tauMax && d[(size_t) tau + 1] < d[(size_t) tau])
                    ++tau;
                best = tau;
                break;
            }
        }

        if (best < 0)
            return {};

        // parabolic interpolation for sub-sample accuracy
        float refined = (float) best;
        if (best > 1 && best < tauMax)
        {
            const float a = d[(size_t) best - 1], b = d[(size_t) best], c = d[(size_t) best + 1];
            const float denom = a - 2.0f * b + c;
            if (std::abs (denom) > 1.0e-9f)
                refined += 0.5f * (a - c) / denom;
        }

        return { refined, d[(size_t) best] };
    }
}

Result detect (const float* x, int n, double sampleRate)
{
    if (x == nullptr || sampleRate <= 0.0)
        return {};

    const int window = 1024;
    const int tauMax = std::min (2048, (int) (sampleRate / 45.0));   // lowest ~45 Hz
    const int tauMin = std::max (2, (int) (sampleRate / 4200.0));    // highest ~4.2 kHz
    const int frameLen = window + tauMax + 1;

    if (n < frameLen)
        return {};

    // Skip the attack: start just after the loudest point.
    int peak = 0;
    float peakVal = 0.0f;
    const int searchEnd = std::min (n, (int) (sampleRate * 1.5));
    for (int i = 0; i < searchEnd; ++i)
        if (std::abs (x[i]) > peakVal) { peakVal = std::abs (x[i]); peak = i; }

    if (peakVal < 1.0e-4f)
        return {};

    int start = std::min (peak + (int) (sampleRate * 0.02), n - frameLen);
    start = std::max (0, start);

    std::vector<float> d, hzs, aps;
    const int hop = window / 2;

    for (int f = 0; f < 8 && start + frameLen <= n; ++f, start += hop)
    {
        float rms = 0.0f;
        for (int j = 0; j < window; ++j)
            rms += x[start + j] * x[start + j];
        rms = std::sqrt (rms / (float) window);

        if (rms < peakVal * 0.02f)
            break; // decayed into silence

        auto r = yinFrame (x + start, window, tauMin, tauMax, d);
        if (r.tau > 0.0f)
        {
            hzs.push_back ((float) sampleRate / r.tau);
            aps.push_back (r.aperiodicity);
        }
    }

    if (hzs.size() < 2)
        return {};

    std::sort (hzs.begin(), hzs.end());
    std::sort (aps.begin(), aps.end());
    const float medianHz = hzs[hzs.size() / 2];

    // frames must mostly agree (within ~a semitone) to count as pitched
    int agree = 0;
    for (auto h : hzs)
        if (std::abs (12.0f * std::log2 (h / medianHz)) < 1.0f)
            ++agree;

    if (agree * 3 < (int) hzs.size() * 2)
        return {};

    return { medianHz, 1.0f - aps[aps.size() / 2] };
}
}
