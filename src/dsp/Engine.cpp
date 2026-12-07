#include "Engine.h"

#include <numbers>

namespace mathshaper
{
std::unique_ptr<Engine::Oversampling> Engine::makeOversampler(int blockSize)
{
    auto oversampler = std::make_unique<Oversampling>(
        1, 2, Oversampling::filterHalfBandFIREquiripple, true, true);
    oversampler->initProcessing(size_t(blockSize));
    return oversampler;
}

int Engine::nominalLatency()
{
    static const auto samples = juce::roundToInt(makeOversampler(1)->getLatencyInSamples());
    return samples;
}

void Engine::Channel::resetWet() noexcept
{
    std::fill(driveDelay.begin(), driveDelay.end(), 0.0);
    if (oversampler)
        oversampler->reset();
    dc1 = dc2 = 0;
}

int Engine::prepare(double rate, int blockSize, int channelCount)
{
    const auto sampleRate = std::isfinite(rate) && rate > 20 ? rate : 44100.0;
    numChannels = std::clamp(channelCount, 1, 2);
    chunkSize = std::clamp(blockSize, 1, 4096);
    rampLength = std::max(1, juce::roundToInt(0.010 * sampleRate));
    window = std::max(1, juce::roundToInt(0.075 * sampleRate));

    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto& channel = channels[size_t(ch)];
        channel.oversampler = makeOversampler(chunkSize);
        latency = juce::roundToInt(channel.oversampler->getLatencyInSamples());
        channel.dryDelay.assign(size_t(latency), 0);
        channel.driveDelay.assign(size_t(latency), 0);
    }

    wetBuffer.setSize(numChannels, chunkSize);
    frames.resize(size_t(chunkSize));
    const double w = 2 * std::numbers::pi * 10 / sampleRate;
    const double c = std::cos(w), alpha = std::sin(w) / (2 * std::sqrt(0.5));
    b0 = (1 + c) / (2 * (1 + alpha));
    b1 = -2 * b0;
    a1 = -2 * c / (1 + alpha);
    a2 = (1 - alpha) / (1 + alpha);
    for (auto* gain : { &drive, &mix, &dc, &oversamplingMix })
        gain->reset(rampLength);
    reset();
    return latency;
}

void Engine::reset() noexcept
{
    for (auto& channel : channels)
    {
        std::fill(channel.dryDelay.begin(), channel.dryDelay.end(), 0.0f);
        channel.cursor = 0;
        channel.priming = latency;
        channel.resetWet();
    }
    snap = true;
}

void Engine::apply(const CurveUpdate& update) noexcept
{
    quality = update.oversampling;
    if (update.immediate)
    {
        deadline = -1;
        fadeRemaining = 0;
        reset();
        if (update.valid)
            tables[active] = update.table;
        valid = update.valid;
        currentRevision = update.revision;
        return;
    }

    if (!update.valid)
    {
        valid = false;
        deadline = -1;
        fadeRemaining = 0;
        mix.setCurrentAndTargetValue(0);
        currentRevision = update.revision;
        for (auto& channel : channels)
            channel.resetWet();
        return;
    }

    if (valid && tables[fadeRemaining > 0 ? 1 - active : active] == update.table)
    {
        deadline = -1;
        if (fadeRemaining > 0)
            fadingRevision = update.revision;
        else
            currentRevision = update.revision;
        return;
    }

    pending = update.table;
    pendingRevision = update.revision;
    if (deadline < 0)
        deadline = window;
}

void Engine::startDueTransition(uint64_t requestedRevision) noexcept
{
    if (deadline != 0 || fadeRemaining != 0 || pendingRevision != requestedRevision)
        return;

    deadline = -1;
    if (!valid)
    {
        tables[active] = pending;
        valid = true;
        currentRevision = pendingRevision;
    }
    else
    {
        tables[1 - active] = pending;
        fadingRevision = pendingRevision;
        fadeRemaining = rampLength;
    }
}

void Engine::finishChunk(int length) noexcept
{
    if (deadline >= 0)
        deadline = std::max(0, deadline - length);
    if (fadeRemaining > 0)
    {
        fadeRemaining -= length;
        if (fadeRemaining == 0)
        {
            active = 1 - active;
            currentRevision = fadingRevision;
        }
    }
}

double Engine::shape(double input, double fade) const noexcept
{
    if (!valid)
        return 0;
    const auto value = lookup(tables[active], input);
    return fade == 0 ? value : std::lerp(value, lookup(tables[1 - active], input), fade);
}

void Engine::process(juce::AudioBuffer<float>& buffer, Controls controls, uint64_t requestedRevision) noexcept
{
    if (chunkSize == 0 || buffer.getNumChannels() < numChannels)
        return;
    juce::ScopedNoDenormals noDenormals;
    const auto gain = std::pow(10.0, double(controls.driveDb) / 20);
    const auto set = [this](auto& ramp, double value)
    {
        if (snap)
            ramp.setCurrentAndTargetValue(value);
        else
            ramp.setTargetValue(value);
    };
    set(drive, gain);
    set(dc, controls.dcBlock ? 1 : 0);
    set(oversamplingMix, quality == 4 ? 1 : 0);
    set(mix, valid && !controls.bypass ? controls.mix / 100.0 : 0);
    snap = false;

    for (int offset = 0; offset < buffer.getNumSamples();)
    {
        startDueTransition(requestedRevision);
        mix.setTargetValue(valid && !controls.bypass ? controls.mix / 100.0 : 0);
        int length = std::min(chunkSize, buffer.getNumSamples() - offset);
        if (deadline > 0)
            length = std::min(length, deadline);
        if (fadeRemaining > 0)
            length = std::min(length, fadeRemaining);

        // Cut at a non-finite sample so only that channel is reset at that sample.
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const auto* samples = buffer.getReadPointer(ch, offset);
            for (int i = 0; i < length; ++i)
                if (!std::isfinite(samples[i]))
                {
                    length = std::max(1, i);
                    break;
                }
        }
        processChunk(buffer, offset, length);
        finishChunk(length);
        offset += length;
    }
}

void Engine::processChunk(juce::AudioBuffer<float>& buffer, int offset, int length) noexcept
{
    for (int i = 0; i < length; ++i)
    {
        frames[size_t(i)] = { drive.getNextValue(), mix.getNextValue(), dc.getNextValue(),
                              oversamplingMix.getNextValue(),
                              fadeRemaining > 0 ? double(rampLength - fadeRemaining + i + 1) / rampLength : 0 };
    }
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto& channel = channels[size_t(ch)];
        auto* source = buffer.getWritePointer(ch, offset);
        auto* driven = wetBuffer.getWritePointer(ch);
        if (!std::isfinite(source[0]))
            channel.resetWet();

        for (int i = 0; i < length; ++i)
        {
            const auto input = std::isfinite(source[i]) ? source[i] * frames[size_t(i)].drive : 0.0;
            // Protect the float resampling filters from arithmetic overflow on corrupted hot input.
            driven[i] = float(std::clamp(input, -1.0e20, 1.0e20));
        }

        auto block = juce::dsp::AudioBlock<float>(wetBuffer).getSingleChannelBlock(size_t(ch))
                                                           .getSubBlock(0, size_t(length));
        auto elevated = channel.oversampler->processSamplesUp(block);
        auto* oversampled = elevated.getChannelPointer(0);
        for (size_t i = 0; i < elevated.getNumSamples(); ++i)
            oversampled[i] = float(shape(oversampled[i], frames[i / 4].fade));
        channel.oversampler->processSamplesDown(block);

        for (int i = 0; i < length; ++i)
        {
            const auto& frame = frames[size_t(i)];
            auto& input = source[i];
            float delayedDry = input;
            double delayedDrive = std::isfinite(input) ? input * frame.drive : 0.0;
            if (latency > 0)
            {
                std::swap(delayedDry, channel.dryDelay[channel.cursor]);
                std::swap(delayedDrive, channel.driveDelay[channel.cursor]);
                if (++channel.cursor == size_t(latency))
                    channel.cursor = 0;
            }
            const double direct = channel.priming > 0 ? 0 : shape(delayedDrive, frame.fade);
            if (channel.priming > 0)
                --channel.priming;
            const double wet = std::lerp(direct, double(driven[i]), frame.quality);
            const double filtered = b0 * wet + channel.dc1;
            channel.dc1 = b1 * wet - a1 * filtered + channel.dc2;
            channel.dc2 = b0 * wet - a2 * filtered;

            if (frame.wet == 0)
                input = delayedDry;
            else
            {
                const double output = std::lerp(double(delayedDry), std::lerp(wet, filtered, frame.dc), frame.wet);
                if (std::isfinite(input) && std::isfinite(output)
                    && std::abs(output) <= std::numeric_limits<float>::max()
                    && std::isfinite(channel.dc1) && std::isfinite(channel.dc2))
                    input = float(output);
                else
                {
                    input = 0;
                    // A delayed non-finite dry sample must not reset a recovered channel again.
                    if (!std::isfinite(channel.dc1) || !std::isfinite(channel.dc2))
                        channel.resetWet();
                }
            }
        }
    }
}
}
