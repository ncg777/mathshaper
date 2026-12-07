#pragma once

#include "core/Curve.h"
#include <juce_dsp/juce_dsp.h>

namespace mathshaper
{
struct Controls
{
    bool bypass = true;
    float driveDb = 0;
    float mix = 100;
    bool dcBlock = true;
};

struct CurveUpdate
{
    Table table {};
    uint64_t revision = 0;
    bool valid = false;
    bool immediate = false;
    int oversampling = 4;
};

class Engine
{
public:
    static int nominalLatency();
    int prepare(double sampleRate, int blockSize, int channelCount);
    void reset() noexcept;
    void apply(const CurveUpdate&) noexcept;
    void process(juce::AudioBuffer<float>&, Controls, uint64_t requestedRevision) noexcept;
    uint64_t activeRevision() const noexcept { return currentRevision; }

private:
    using Oversampling = juce::dsp::Oversampling<float>;
    static std::unique_ptr<Oversampling> makeOversampler(int blockSize);
    struct Channel
    {
        std::unique_ptr<Oversampling> oversampler;
        std::vector<float> dryDelay;
        std::vector<double> driveDelay;
        size_t cursor = 0;
        int priming = 0;
        double dc1 = 0, dc2 = 0;
        void resetWet() noexcept;
    };

    struct Frame
    {
        double drive, wet, dc, quality;
        double fade;
    };

    double shape(double input, double fade) const noexcept;
    void processChunk(juce::AudioBuffer<float>&, int offset, int length) noexcept;
    void startDueTransition(uint64_t requestedRevision) noexcept;
    void finishChunk(int length) noexcept;

    std::array<Channel, 2> channels;
    std::vector<Frame> frames;
    juce::AudioBuffer<float> wetBuffer;
    std::array<Table, 2> tables {};
    Table pending {};
    uint64_t currentRevision = 0, pendingRevision = 0, fadingRevision = 0;
    int active = 0, deadline = -1, fadeRemaining = 0;
    int chunkSize = 0, numChannels = 0, latency = 0, rampLength = 0, window = 0;
    bool valid = false, snap = true;
    int quality = 4;
    double b0 = 0, b1 = 0, a1 = 0, a2 = 0;
    juce::SmoothedValue<double> drive, mix, dc, oversamplingMix;
};
}
