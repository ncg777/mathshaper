#include "Processor.h"
#include "Editor.h"

#include <deque>
#include <limits>

namespace mathshaper
{
namespace
{
constexpr unsigned readyBit = 4;
static_assert(std::atomic<unsigned>::is_always_lock_free && std::atomic<uint64_t>::is_always_lock_free);

float safe(float input, float minimum, float maximum, float fallback)
{
    return std::isfinite(input) ? std::clamp(input, minimum, maximum) : fallback;
}
}

Processor::Processor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                     .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      bypass(new juce::AudioParameterBool({"bypass", 1}, "Bypass", true)),
      dcBlock(new juce::AudioParameterBool({"dcBlock", 1}, "DC block", true)),
      inputDrive(new juce::AudioParameterFloat({"inputDriveDb", 1}, "Input Drive",
          {-24.0f, 36.0f}, 0.0f, juce::AudioParameterFloatAttributes().withLabel("dB")
              .withStringFromValueFunction([](float v, int) { return juce::String(v, 1); }))),
      mix(new juce::AudioParameterFloat({"mix", 1}, "Mix",
          {0.0f, 100.0f}, 100.0f, juce::AudioParameterFloatAttributes().withLabel("%")
              .withStringFromValueFunction([](float v, int) { return juce::String(v, 1); }))),
      requestedKey(curveKey(shape))
{
    addParameter(bypass);
    addParameter(inputDrive);
    addParameter(mix);
    addParameter(dcBlock);
    setLatencySamples(Engine::nominalLatency());
    publish(buildCurve(requestedKey), 1, true);
    worker = std::thread(&Processor::buildLoop, this);
}

Processor::~Processor()
{
    {
        const std::lock_guard lock(modelMutex);
        stopping = true;
    }
    changed.notify_one();
    worker.join();
}

void Processor::Mailbox::push(const CurveUpdate& update) noexcept
{
    slots[back] = update;
    back = middle.exchange(back | readyBit, std::memory_order_acq_rel) & 3;
}

const CurveUpdate* Processor::Mailbox::pop() noexcept
{
    if ((middle.load(std::memory_order_acquire) & readyBit) == 0)
        return nullptr;
    front = middle.exchange(front, std::memory_order_acq_rel) & 3;
    return &slots[front];
}

bool Processor::isBusesLayoutSupported(const BusesLayout& layout) const
{
    const auto output = layout.getMainOutputChannelSet();
    return layout.getMainInputChannelSet() == output
        && (output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo());
}

Controls Processor::readControls() const
{
    return { bypass->get(), safe(inputDrive->get(), -24, 36, 0),
             safe(mix->get(), 0, 100, 100), dcBlock->get() };
}

double Processor::getTailLengthSeconds() const
{
    const auto controls = readControls();
    if (controls.bypass || controls.mix <= 0)
        return 0.01; // Allow an in-progress mix ramp to complete.
    return dcBias.load(std::memory_order_relaxed) && !controls.dcBlock
        ? std::numeric_limits<double>::infinity() : 1.1;
}

void Processor::prepareToPlay(double rate, int block)
{
    const int latency = engine.prepare(rate, block, getTotalNumInputChannels());
    {
        const std::lock_guard lock(modelMutex);
        resolveImmediately();
        lastControls = readControls();
    }
    setLatencySamples(latency);
}

void Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    process(buffer, false);
}

void Processor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    process(buffer, true);
}

void Processor::process(juce::AudioBuffer<float>& buffer, bool hostBypass)
{
    if (resetRequested.exchange(false, std::memory_order_relaxed))
        engine.reset();

    const auto sequence = restoreSequence.load(std::memory_order_acquire);
    if ((sequence & 1) == 0)
    {
        const auto controls = readControls();
        if (const auto* update = initialMailbox.pop())
            pendingInitial = update;
        if (const auto* update = curveMailbox.pop())
            pendingCurve = update;

        if (sequence == restoreSequence.load(std::memory_order_acquire))
        {
            lastControls = controls;
            if (pendingInitial)
                engine.apply(*pendingInitial);
            if (pendingCurve && pendingCurve->revision == requestedVersion.load(std::memory_order_acquire))
                engine.apply(*pendingCurve);
            pendingInitial = pendingCurve = nullptr;
        }
    }
    auto activeControls = lastControls;
    activeControls.bypass |= hostBypass;
    engine.process(buffer, activeControls, requestedVersion.load(std::memory_order_acquire));
    audibleVersion.store(engine.activeRevision(), std::memory_order_relaxed);
}

Processor::View Processor::view() const
{
    const std::lock_guard lock(modelMutex);
    return {shape, preview, syntaxError, editVersion, requestedVersion.load(std::memory_order_relaxed),
            validatedVersion, audibleVersion.load(std::memory_order_relaxed)};
}

void Processor::editShape(const std::function<void(ShapeSettings&)>& edit)
{
    {
        const std::lock_guard lock(modelMutex);
        auto updated = shape;
        edit(updated);
        if (updated == shape)
            return;
        if (updated.expression != shape.expression)
            syntaxError = reconcileCustom(updated);
        else
            updated.customParameters = normalizedRows(updated.customParameters);
        auto key = curveKey(updated);
        if (key != requestedKey || updated.oversampling != shape.oversampling)
        {
            requestedKey = std::move(key);
            requestedVersion.fetch_add(1, std::memory_order_release);
            workPending = true;
        }
        shape = std::move(updated);
        ++editVersion;
    }
    changed.notify_one();
    updateHostDisplay(juce::AudioProcessorListener::ChangeDetails{}.withNonParameterStateChanged(true));
}

void Processor::publish(CurveResult result, uint64_t revision, bool immediate)
{
    preview = std::move(result);
    validatedVersion = revision;
    dcBias.store(preview.valid() && preview.table[2048] != 0, std::memory_order_relaxed);
    (immediate ? initialMailbox : curveMailbox).push(
        {preview.table, revision, preview.valid(), immediate, shape.oversampling});
}

void Processor::resolveImmediately()
{
    workPending = false;
    const auto revision = requestedVersion.fetch_add(1, std::memory_order_release) + 1;
    if (validatedVersion + 1 == revision)
        publish(preview, revision, true);
    else
        publish(buildCurve(requestedKey), revision, true);
}

void Processor::buildLoop()
{
    struct Cached { CurveKey key; CurveResult result; };
    std::deque<Cached> cache;
    while (true)
    {
        std::unique_lock lock(modelMutex);
        changed.wait(lock, [this] { return stopping || workPending; });
        if (stopping)
            return;
        auto key = requestedKey;
        const auto revision = requestedVersion.load(std::memory_order_relaxed);
        workPending = false;
        lock.unlock();

        CurveResult result;
        const auto match = std::ranges::find(cache, key, &Cached::key);
        if (match == cache.end())
            result = buildCurve(key);
        else
        {
            result = std::move(match->result);
            cache.erase(match);
        }
        cache.push_front({std::move(key), result});
        if (cache.size() > 32)
            cache.pop_back();

        lock.lock();
        if (!stopping && revision == requestedVersion.load(std::memory_order_relaxed))
            publish(std::move(result), revision, false);
    }
}

void Processor::getStateInformation(juce::MemoryBlock& output)
{
    const std::lock_guard lock(modelMutex);
    output = encodeState({shape, readControls()});
}

void Processor::setStateInformation(const void* data, int size)
{
    auto decoded = decodeState(data, size);
    if (!decoded)
        return;
    auto key = curveKey(decoded->shape);
    auto result = buildCurve(key);
    const std::array<juce::RangedAudioParameter*, 4> parameters {bypass, dcBlock, inputDrive, mix};
    const std::array values {float(decoded->controls.bypass), float(decoded->controls.dcBlock),
                             decoded->controls.driveDb, decoded->controls.mix};
    std::array<bool, 4> parameterChanged {};
    {
        const std::lock_guard lock(modelMutex);
        restoreSequence.fetch_add(1, std::memory_order_acq_rel);
        workPending = false;
        shape = std::move(decoded->shape);
        syntaxError = reconcileCustom(shape);
        requestedKey = std::move(key);
        ++editVersion;
        const auto revision = requestedVersion.fetch_add(1, std::memory_order_release) + 1;
        for (size_t i = 0; i < parameters.size(); ++i)
        {
            const auto target = parameters[i]->convertTo0to1(values[i]);
            if (parameterChanged[i] = parameters[i]->getValue() != target; parameterChanged[i])
                parameters[i]->setValue(target);
        }
        publish(std::move(result), revision, true);
        restoreSequence.fetch_add(1, std::memory_order_release);
    }
    for (size_t i = 0; i < parameters.size(); ++i)
        if (parameterChanged[i])
            parameters[i]->sendValueChangedMessageToListeners(parameters[i]->getValue());
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor(*this); }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new mathshaper::Processor(); }
