#pragma once
#include <cmath>

// Finds the fundamental of a sound (YIN), so a sample can be played back
// "in tune": press C on the keyboard and you hear a real C.
namespace veltha::pitch
{
    struct Result
    {
        float hz = 0.0f;          // 0 = no clear pitch (noise, clicks, etc.)
        float confidence = 0.0f;  // 0..1
        bool isPitched() const noexcept { return hz > 0.0f; }
    };

    Result detect (const float* mono, int numSamples, double sampleRate);

    inline float hzToMidi (float hz) { return 69.0f + 12.0f * std::log2 (hz / 440.0f); }
}
