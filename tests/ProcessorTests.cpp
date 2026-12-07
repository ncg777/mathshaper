#include "plugin/Processor.h"
#include <cmath>
#include <bit>
#include <chrono>
#include <fstream>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <filesystem>

using namespace mathshaper;

void expect(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void restore(Processor& processor, const State& state)
{
    auto blob = encodeState(state);
    processor.setStateInformation(blob.getData(), int(blob.getSize()));
}

void run(Processor& processor, juce::AudioBuffer<float>& data)
{
    juce::MidiBuffer midi;
    processor.processBlock(data, midi);
}

void verifyTransitions()
{
    Engine engine;
    engine.prepare(48000, 128, 1);
    const Controls controls{false, 0, 100, false};
    const auto install = [&](uint64_t revision, double value, bool immediate)
    {
        Table table;
        table.fill(float(value));
        engine.apply({table, revision, true, immediate, 1});
    };
    const auto advance = [&](int count, uint64_t request)
    {
        juce::AudioBuffer<float> audio(1, count);
        audio.clear();
        engine.process(audio, controls, request);
        return audio;
    };

    install(1, 0, true);
    advance(200, 1);
    install(2, 0.25, false);
    advance(2400, 2);
    install(3, 0.5, false);
    const auto signal = advance(1681, 3);
    expect(signal.getSample(0, 1199) == 0, "Curve changed ahead of the 75 ms deadline");
    expect(std::abs(signal.getSample(0, 1200) - 0.5f / 480) < 1e-7f, "Fade start");
    expect(signal.getSample(0, 1679) == 0.5f && engine.activeRevision() == 3, "Fade completion");

    install(4, 1, false);
    const auto held = advance(4000, 5);
    expect(held.getSample(0, 3999) == 0.5f, "Superseded pending curve became audible");
    engine.apply({{}, 5, false, false, 1});
    const auto dry = advance(7, 5);
    expect(dry.getSample(0, 0) == 0 && engine.activeRevision() == 5, "Invalid curve did not bypass");
}

int main(int argc, char** argv)
try
{
    juce::ScopedJuceInitialiser_GUI juce;
    Processor processor;
    const int declaredLatency = processor.getLatencySamples();
    processor.prepareToPlay(48000, 64);
    const int latency = processor.getLatencySamples();
    expect(latency > 0 && latency == declaredLatency, "Missing or changed oversampler latency");
    juce::AudioBuffer<float> input(2, latency + 4000);
    input.clear();
    input.setSample(0, 0, 4);
    input.setSample(0, 1, -0.0f);
    input.setSample(1, 1, -3);
    run(processor, input);
    expect(input.getSample(0, latency) == 4 && input.getSample(1, latency + 1) == -3, "Aligned dry");
    expect(std::signbit(input.getSample(0, latency + 1)), "Dry signed zero");

    State state;
    state.shape.oversampling = 1;
    state.shape.curve = "custom";
    state.shape.expression = "sin(3*x)+0.15";
    state.shape.builtinParameters["staircase"]["n"] = 7;
    state.controls = {false, 7, 37, true};
    expect(argc == 2, "Missing fixture argument");
    std::ifstream oracle(std::filesystem::path(argv[1]) / "render-le.f32", std::ios::binary);
    expect(bool(oracle), "Missing render oracle");
    const auto read = [&]
    {
        uint32_t bits = 0;
        for (int shift = 0; shift < 32; shift += 8)
        {
            auto byte = oracle.get();
            expect(byte != EOF, "Incomplete render oracle");
            bits |= uint32_t(byte) << shift;
        }
        return std::bit_cast<float>(bits);
    };
    juce::AudioBuffer<float> rendered(2, 4096 + latency);
    rendered.clear();
    for (int i = 0; i < 4096; ++i)
        rendered.setSample(0, i, read());
    restore(processor, state);
    run(processor, rendered);
    for (int i = 0; i < 4096; ++i)
        expect(std::abs(rendered.getSample(0, i + latency) - read()) < 2e-6f, "GateRunner render mismatch");

    state.shape.expression = "sin(k*x)";
    state.shape.customParameters[0].step = 1.2345678901234568e-13;
    restore(processor, state);
    juce::MemoryBlock saved;
    processor.getStateInformation(saved);
    const auto decoded = decodeState(saved.getData(), int(saved.getSize()));
    expect(decoded && decoded->shape == state.shape, "Exact state round-trip");

    state.shape.expression = "0.5";
    state.controls = {false, 0, 100, false};
    restore(processor, state);
    input.clear();
    run(processor, input);
    expect(input.getSample(0, latency) == 0.5f, "Immediate recalled custom curve");
    expect(std::isinf(processor.getTailLengthSeconds()), "Bias on silence");

    const std::string future = R"({"schemaVersion":2,"waveshaper":{}})";
    processor.setStateInformation(future.data(), int(future.size()));
    expect(processor.view().shape.expression == "0.5", "Atomic rejection of future schema");
    const std::string malformed = R"({"schemaVersion":1} {})";
    expect(!decodeState(malformed.data(), int(malformed.size())), "Rejected trailing state");

    processor.editShape([](ShapeSettings& shape) { shape.expression = "1/(x-1/4096)"; });
    for (int i = 0; i < 200 && processor.view().validated != processor.view().requested; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    expect(!processor.view().preview.valid(), "Worker failed to reject invalid curve");
    input.clear();
    input.setSample(1, 1, 4);
    run(processor, input);
    expect(input.getSample(0, latency) == 0 && input.getSample(1, latency + 1) == 4, "Invalid dry");
    processor.getStateInformation(saved);
    const auto invalid = decodeState(saved.getData(), int(saved.getSize()));
    expect(invalid && invalid->shape.expression == "1/(x-1/4096)", "Invalid text was lost");
    verifyTransitions();

    const auto spectrum = [&](int mode, double amplitude)
    {
        state.shape.curve = "hard-clip";
        state.shape.oversampling = mode;
        restore(processor, state);
        juce::AudioBuffer<float> samples(2, 50048);
        samples.clear();
        for (int i = 0; i < samples.getNumSamples(); ++i)
            samples.setSample(0, i, float(amplitude * std::sin(2 * std::numbers::pi * 7500 * i / 48000)));
        run(processor, samples);
        double real = 0, imaginary = 0;
        for (int i = 2048; i < 50048; ++i)
        {
            const auto phase = 2 * std::numbers::pi * 10500 * i / 48000;
            real += samples.getSample(0, i) * std::cos(phase);
            imaginary += samples.getSample(0, i) * std::sin(phase);
        }
        return std::hypot(real, imaginary);
    };
    for (auto [amplitude, minimumDb] : {std::pair{0.75, 12.0}, std::pair{0.8, 8.0}})
    {
        const auto rejection = 20 * std::log10(spectrum(1, amplitude) / spectrum(4, amplitude));
        std::cout << "4x alias reduction at 10.5 kHz with amplitude " << amplitude
                  << ": " << rejection << " dB\n";
        expect(rejection >= minimumDb, "4x alias rejection shortfall");
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    editor->setSize(680, 460);
    expect(editor->getWidth() == 680, "Resizable editor");
    juce::ComboBox* modeMenu = nullptr;
    juce::TextButton* curveButton = nullptr;
    for (auto* child : editor->getChildren())
    {
        if (child->getTitle() == "Oversampling")
            modeMenu = dynamic_cast<juce::ComboBox*>(child);
        if (child->getTitle() == "Choose a transfer curve")
            curveButton = dynamic_cast<juce::TextButton*>(child);
    }
    expect(modeMenu && modeMenu->getItemText(0).toStdString() == "1\xc3\x97 oversampling"
                    && modeMenu->getItemText(1).toStdString() == "4\xc3\x97 oversampling",
           "Oversampling uses the multiplication character");
    expect(curveButton && curveButton->getButtonText().toStdString().ends_with("\xe2\x96\xbe"),
           "Curve picker uses a single down arrow");
    return 0;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
