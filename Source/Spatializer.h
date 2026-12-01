#pragma once
#include <memory>

// Places a sound in 3D around the listener and renders it as binaural stereo
// (for headphones). On macOS this uses Apple's own spatial renderer
// (AUSpatialMixer: HRTF, personalised spatial audio where available, and its
// built-in room reverb). Elsewhere, or if that fails, a simpler built-in
// binaural panner is used.
class Spatializer
{
public:
    struct Position
    {
        float azimuth = 0.0f;    // degrees, 0 = front, +90 = right, 180 = behind
        float elevation = 0.0f;  // degrees, +90 = straight above
        float distance = 2.0f;   // metres
    };

    enum Room { smallRoom, mediumRoom, largeRoom, mediumHall, largeHall, plate, cathedral, numRooms };

    Spatializer();
    ~Spatializer();

    void prepare (double sampleRate, int maxBlockSize);

    // in: the dry stereo signal (pass the same pointer twice for mono).
    // The left and right channels become two sources, `widthDegrees` apart.
    // out: binaural stereo, overwritten.
    void process (const float* inL, const float* inR, float* outL, float* outR, int numSamples,
                  Position centre, float widthDegrees, float ambiencePercent, int room);

    bool isUsingApple() const;

private:
    struct Portable;
    struct Apple;
    std::unique_ptr<Portable> portable;
    std::unique_ptr<Apple> apple;
};
