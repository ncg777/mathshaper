#pragma once

#include "Processor.h"

namespace mathshaper
{
class Editor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Editor(Processor&);
    ~Editor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    class Graph;
    class Coefficient;
    void timerCallback() override;
    void showCurves();
    void updateView(const Processor::View&);
    void layoutRows();

    Processor& processor;
    juce::LookAndFeel_V4 colours;
    juce::Label title, formulaCaption, counter, formulaDisplay, status, driveCaption, mixCaption, coefficientsCaption;
    juce::ToggleButton enable{"Enable"}, dc{"DC block"};
    juce::TextButton curve, resetButton{"Reset"};
    juce::TextEditor formula;
    juce::ComboBox quality;
    juce::Slider drive, mix;
    std::unique_ptr<juce::ParameterAttachment> bypassAttachment;
    std::unique_ptr<juce::SliderParameterAttachment> driveAttachment, mixAttachment;
    std::unique_ptr<juce::ButtonParameterAttachment> dcAttachment;
    std::unique_ptr<Graph> graph;
    juce::Viewport viewport;
    juce::Component rowList;
    std::vector<std::unique_ptr<Coefficient>> coefficients;
    std::string lastCurve;
    std::vector<std::string> names;
    uint64_t displayedEdit = 0, displayedValidation = 0;
};
}
