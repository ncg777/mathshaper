#pragma once

#include "plugin/State.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace mathshaper
{
class Processor final : public juce::AudioProcessor
{
public:
    Processor();
    ~Processor() override;

    struct View
    {
        ShapeSettings shape;
        CurveResult preview;
        std::string syntaxError;
        uint64_t edit, requested, validated, audible;
    };

    View view() const;
    void editShape(const std::function<void(ShapeSettings&)>& edit);

    juce::AudioParameterBool& bypassParameter() const { return *bypass; }
    juce::AudioParameterBool& dcParameter() const { return *dcBlock; }
    juce::AudioParameterFloat& driveParameter() const { return *inputDrive; }
    juce::AudioParameterFloat& mixParameter() const { return *mix; }

    const juce::String getName() const override { return "mathshaper"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypass; }

    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void prepareToPlay(double rate, int block) override;
    void releaseResources() override {}
    void reset() override { resetRequested.store(true, std::memory_order_relaxed); }
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;

    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

private:
    // The worker and state loader serialize publication under modelMutex. The audio
    // reader owns its front slot until the exchange, even if many writes intervene.
    struct Mailbox
    {
        void push(const CurveUpdate&) noexcept;
        const CurveUpdate* pop() noexcept;
        std::array<CurveUpdate, 3> slots;
        std::atomic<unsigned> middle{1};
        unsigned back = 2, front = 0;
    };

    Controls readControls() const;
    void process(juce::AudioBuffer<float>&, bool hostBypass);
    void buildLoop();
    void publish(CurveResult result, uint64_t revision, bool immediate);
    void resolveImmediately();

    juce::AudioParameterBool *bypass, *dcBlock;
    juce::AudioParameterFloat *inputDrive, *mix;
    mutable std::mutex modelMutex;
    std::condition_variable changed;
    ShapeSettings shape;
    CurveResult preview;
    CurveKey requestedKey;
    std::string syntaxError;
    uint64_t editVersion = 1, validatedVersion = 0;
    std::atomic<uint64_t> requestedVersion{1}, audibleVersion{0};
    std::atomic<bool> dcBias{false}, resetRequested{false};
    std::atomic<unsigned> restoreSequence{0};
    bool workPending = false, stopping = false;
    Mailbox initialMailbox, curveMailbox;
    const CurveUpdate* pendingInitial = nullptr;
    const CurveUpdate* pendingCurve = nullptr;
    Engine engine;
    Controls lastControls;
    std::thread worker;
};
}
