#include "Editor.h"

#include <charconv>

namespace mathshaper
{
namespace
{
const juce::Colour background{0xff141823}, surface{0xff1c2331}, well{0xff10151f};
const juce::Colour border{0xff36435a}, accent{0xff6de2c5}, text{0xfff2f5fa};
const juce::Colour muted{0xffa9b6cb}, errorColour{0xffffa48d};

juce::String label(std::string_view value)
{
    return juce::String::fromUTF8(value.data(), int(value.size()));
}

juce::String numeric(double value)
{
    char buffer[64];
    const auto converted = std::to_chars(std::begin(buffer), std::end(buffer), value);
    return juce::String::fromUTF8(buffer, int(converted.ptr - buffer));
}

std::optional<double> readNumber(const juce::TextEditor& field)
{
    auto str = field.getText().trim().toStdString();
    if (!str.empty() && str.front() == '+')
        str.erase(0, 1);
    double value = 0;
    const auto result = std::from_chars(str.data(), str.data() + str.size(), value);
    if (!str.empty() && result.ec == std::errc{} && result.ptr == str.data() + str.size()
        && std::isfinite(value))
        return value;
    return {};
}

void caption(juce::Label& target, const juce::String& value, float size = 13)
{
    target.setText(value, juce::dontSendNotification);
    target.setFont(juce::FontOptions(size));
    target.setColour(juce::Label::textColourId, muted);
    target.setBorderSize({});
}

class CurvePicker final : public juce::Component, private juce::ListBoxModel
{
public:
    explicit CurvePicker(std::function<void(std::string)> onPicked) : picked(std::move(onPicked))
    {
        setSize(330, 360);
        search.setTextToShowWhenEmpty("Search curves or groups", muted);
        search.setTitle("Search curves or groups");
        search.onTextChange = [this] { filter(); };
        search.onReturnKey = [this] { choose(list.getSelectedRow()); };
        list.setTitle("Matching curves");
        list.setRowHeight(27);
        addAndMakeVisible(search);
        addAndMakeVisible(list);
        filter();
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(10);
        search.setBounds(area.removeFromTop(32));
        area.removeFromTop(6);
        list.setBounds(area);
    }

    void visibilityChanged() override
    {
        if (isShowing())
            search.grabKeyboardFocus();
    }

private:
    struct Entry { std::string id; juce::String title; };
    void filter()
    {
        rows.clear();
        const auto query = search.getText().trim();
        std::string_view group;
        for (const auto& definition : builtins())
        {
            const auto title = label(definition.title);
            const auto category = label(definition.group);
            if (!(title + " " + category).containsIgnoreCase(query) && query.isNotEmpty())
                continue;
            if (group != definition.group)
            {
                rows.push_back({{}, category});
                group = definition.group;
            }
            rows.push_back({std::string(definition.id), title});
        }
        if (query.isEmpty() || juce::String("Custom").containsIgnoreCase(query))
            rows.push_back({"custom", "Custom"});
        list.updateContent();
        list.deselectAllRows();
        if (!rows.empty())
            list.selectRow(rows[0].id.empty() ? 1 : 0);
    }

    void choose(int row)
    {
        if (!juce::isPositiveAndBelow(row, int(rows.size())) || rows[size_t(row)].id.empty())
            return;
        picked(rows[size_t(row)].id);
        if (auto* callout = findParentComponentOfClass<juce::CallOutBox>())
            callout->dismiss();
    }

    int getNumRows() override { return int(rows.size()); }
    juce::String getNameForRow(int row) override
    {
        return juce::isPositiveAndBelow(row, int(rows.size())) ? rows[size_t(row)].title : juce::String{};
    }
    void listBoxItemClicked(int row, const juce::MouseEvent&) override { choose(row); }
    void returnKeyPressed(int row) override { choose(row); }
    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        if (!juce::isPositiveAndBelow(row, int(rows.size())))
            return;
        const auto& entry = rows[size_t(row)];
        if (selected)
            g.fillAll(border);
        g.setColour(entry.id.empty() ? accent : text);
        g.setFont(entry.id.empty() ? 12.0f : 15.0f);
        g.drawText(entry.title, entry.id.empty() ? 7 : 19, 0, width - 25, height, juce::Justification::centredLeft);
    }

    std::function<void(std::string)> picked;
    std::vector<Entry> rows;
    juce::TextEditor search;
    juce::ListBox list{"Curves", this};
};
}

class Editor::Graph final : public juce::Component
{
public:
    Graph()
    {
        setTitle("Waveshaper transfer curve");
        setDescription("Horizontal input and vertical output, both from minus one to plus one.");
        setAccessible(true);
    }

    void update(const CurveResult& result)
    {
        table = result.table;
        valid = result.valid();
        setDescription(valid ? "Horizontal input and vertical output, both from minus one to plus one."
                             : "Identity transfer while the formula is invalid.");
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        g.setColour(well);
        g.fillRoundedRectangle(bounds, 9);
        auto plot = bounds.withTrimmedLeft(49).withTrimmedTop(17).withTrimmedRight(24).withTrimmedBottom(40);
        if (plot.isEmpty())
            return;
        const auto point = [&](float x, float y)
        {
            return juce::Point<float>{ plot.getX() + (x + 1) * plot.getWidth() * 0.5f,
                                       plot.getY() + (1 - y) * plot.getHeight() * 0.5f };
        };
        g.setColour(border);
        for (const float value : {-1.f, -0.5f, 0.f, 0.5f, 1.f})
        {
            g.drawLine({point(value, -1), point(value, 1)});
            g.drawLine({point(-1, value), point(1, value)});
        }
        const float dashes[] = {4, 5};
        g.setColour(muted.withAlpha(0.55f));
        g.drawDashedLine({point(-1, -1), point(1, 1)}, dashes, 2);
        if (valid)
        {
            juce::Path path;
            path.startNewSubPath(point(-1, table.front()));
            for (size_t i = 1; i < table.size(); ++i)
                path.lineTo(point(float(i) / 2048 - 1, table[i]));
            g.setColour(accent);
            g.strokePath(path, juce::PathStrokeType(2, juce::PathStrokeType::curved));
        }
        g.setColour(muted);
        g.setFont(11.0f);
        for (const float value : {-1.0f, 0.0f, 1.0f})
        {
            const juce::String tick(value < 0 ? "−1" : value > 0 ? "+1" : "0");
            g.drawText(tick, juce::Rectangle<float>(point(value, -1).x - 13, plot.getBottom() + 3, 26, 15),
                       juce::Justification::centred);
            g.drawText(tick, juce::Rectangle<float>(22, point(-1, value).y - 8, 21, 16),
                       juce::Justification::centredRight);
        }
        g.drawText("Input", plot.withY(plot.getBottom() + 20).withHeight(15), juce::Justification::centred);
        juce::Graphics::ScopedSaveState save(g);
        g.addTransform(juce::AffineTransform::rotation(-juce::MathConstants<float>::halfPi, 12, plot.getCentreY()));
        g.drawText("Output", juce::Rectangle<float>(-18, plot.getCentreY() - 8, 60, 16), juce::Justification::centred);
    }

private:
    Table table {};
    bool valid = false;
};

class Editor::Coefficient final : public juce::Component
{
public:
    Coefficient(Editor& parent, ParameterRow row, std::string curveId)
        : owner(parent), item(std::move(row)), curve(std::move(curveId)), canEditRange(curve == "custom")
    {
        caption(name, label(item.name), 14);
        slider.setSliderStyle(juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider.setTitle(label(item.name));
        slider.onValueChange = [this]
        {
            const double raw = slider.getValue();
            const double units = (raw - item.minimum) / item.step;
            updateValue(std::isfinite(units) ? item.minimum + std::round(units) * item.step : raw);
        };
        value.setTitle(label(item.name) + " value");
        value.onReturnKey = value.onFocusLost = [this]
        {
            if (const auto next = readNumber(value))
                updateValue(*next);
            else
                value.setText(numeric(item.value), false);
        };
        expand.setTitle("Edit range for " + label(item.name));
        expand.onClick = [this]
        {
            showing = !showing;
            expand.setButtonText(showing ? "Close" : "Range");
            syncRangeFields();
            for (int i = 0; i < 3; ++i)
            {
                fields[size_t(i)].setVisible(showing);
                labels[size_t(i)].setVisible(showing);
            }
            message.setVisible(showing);
            owner.layoutRows();
        };
        addAndMakeVisible(name);
        addAndMakeVisible(slider);
        addAndMakeVisible(value);
        if (canEditRange)
        {
            addAndMakeVisible(expand);
            const juce::StringArray group{"Min", "Max", "Step"};
            for (int i = 0; i < 3; ++i)
            {
                auto& field = fields[size_t(i)];
                auto& fieldLabel = labels[size_t(i)];
                caption(fieldLabel, group[i], 11);
                field.setTitle(label(item.name) + " " + group[i]);
                field.onReturnKey = field.onFocusLost = [this] { commitRange(); };
                addChildComponent(field);
                addChildComponent(fieldLabel);
            }
            caption(message, {}, 11);
            message.setColour(juce::Label::textColourId, errorColour);
            addChildComponent(message);
        }
        sync(item);
    }

    void sync(const ParameterRow& row)
    {
        const bool rangeChanged = item.minimum != row.minimum || item.maximum != row.maximum || item.step != row.step;
        item = row;
        if (slider.getMinimum() != row.minimum || slider.getMaximum() != row.maximum)
            slider.setRange(row.minimum, row.maximum);
        slider.setValue(row.value, juce::dontSendNotification);
        if (!value.hasKeyboardFocus(false))
            value.setText(numeric(row.value), false);
        if (rangeChanged && showing)
            syncRangeFields();
    }

    int height() const { return showing ? 108 : 44; }
    void resized() override
    {
        auto area = getLocalBounds().reduced(4, 3);
        auto first = area.removeFromTop(31);
        name.setBounds(first.removeFromLeft(56));
        if (canEditRange)
            expand.setBounds(first.removeFromRight(52).reduced(0, 3));
        value.setBounds(first.removeFromRight(76).reduced(3, 2));
        slider.setBounds(first);
        area.removeFromTop(3);
        if (showing)
        {
            const auto fieldsWidth = area.getWidth() / 3;
            auto range = area.removeFromTop(43);
            for (size_t i = 0; i < 3; ++i)
            {
                auto cell = range.removeFromLeft(fieldsWidth).reduced(3, 0);
                labels[i].setBounds(cell.removeFromTop(15));
                fields[i].setBounds(cell);
            }
            message.setBounds(area);
        }
    }

private:
    void updateValue(double next)
    {
        const auto stored = std::clamp(item.step == 1 && !canEditRange ? std::round(next) : next,
                                       item.minimum, item.maximum);
        owner.processor.editShape([&](ShapeSettings& shape)
        {
            if (shape.curve != curve)
                return;
            if (canEditRange)
            {
                for (auto& row : shape.customParameters)
                    if (row.name == item.name)
                        row.value = stored;
            }
            else
                shape.builtinParameters[shape.curve][item.name] = stored;
        });
        item.value = stored;
        value.setText(numeric(stored), false);
        slider.setValue(stored, juce::dontSendNotification);
    }

    void syncRangeFields()
    {
        fields[0].setText(numeric(item.minimum), false);
        fields[1].setText(numeric(item.maximum), false);
        fields[2].setText(numeric(item.step), false);
        message.setText({}, juce::dontSendNotification);
    }

    void commitRange()
    {
        if (!showing)
            return;
        const auto minimum = readNumber(fields[0]), maximum = readNumber(fields[1]), step = readNumber(fields[2]);
        if (!minimum || !maximum || !step || *minimum >= *maximum || *minimum < -1e6 || *maximum > 1e6
            || *step <= 0 || *step > *maximum - *minimum)
        {
            message.setText("Use −1e6 ≤ Min < Max ≤ 1e6 and 0 < Step ≤ range.", juce::dontSendNotification);
            return;
        }
        owner.processor.editShape([&](ShapeSettings& shape)
        {
            if (shape.curve != curve)
                return;
            for (auto& row : shape.customParameters)
                if (row.name == item.name)
                    row = {row.name, std::clamp(row.value, *minimum, *maximum), *minimum, *maximum, *step};
        });
        message.setText({}, juce::dontSendNotification);
    }

    Editor& owner;
    ParameterRow item;
    std::string curve;
    bool canEditRange, showing = false;
    juce::Label name, message;
    juce::TextEditor value;
    juce::Slider slider;
    juce::TextButton expand{"Range"};
    std::array<juce::Label, 3> labels;
    std::array<juce::TextEditor, 3> fields;
};

Editor::Editor(Processor& owner)
    : AudioProcessorEditor(owner), processor(owner), graph(std::make_unique<Graph>())
{
    colours.setColour(juce::ResizableWindow::backgroundColourId, background);
    colours.setColour(juce::TextButton::buttonColourId, surface);
    colours.setColour(juce::TextButton::textColourOffId, text);
    colours.setColour(juce::Label::textColourId, text);
    colours.setColour(juce::ToggleButton::textColourId, text);
    colours.setColour(juce::ToggleButton::tickColourId, accent);
    colours.setColour(juce::Slider::trackColourId, accent);
    colours.setColour(juce::Slider::thumbColourId, accent);
    colours.setColour(juce::Slider::textBoxBackgroundColourId, well);
    colours.setColour(juce::Slider::textBoxOutlineColourId, border);
    colours.setColour(juce::TextEditor::backgroundColourId, well);
    colours.setColour(juce::TextEditor::outlineColourId, border);
    colours.setColour(juce::TextEditor::focusedOutlineColourId, accent);
    colours.setColour(juce::TextEditor::textColourId, text);
    colours.setColour(juce::ListBox::backgroundColourId, well);
    colours.setColour(juce::ComboBox::backgroundColourId, surface);
    setLookAndFeel(&colours);

    caption(title, "mathshaper", 29);
    title.setFont(juce::FontOptions(29, juce::Font::bold));
    title.setColour(juce::Label::textColourId, text);
    caption(formulaCaption, "Formula");
    caption(counter, {});
    counter.setJustificationType(juce::Justification::centredRight);
    caption(formulaDisplay, {}, 15);
    formulaDisplay.setColour(juce::Label::textColourId, text);
    caption(status, {});
    caption(driveCaption, "Input Drive");
    caption(mixCaption, "Mix");
    caption(coefficientsCaption, "Coefficients");

    curve.setTitle("Choose a transfer curve");
    curve.onClick = [this] { showCurves(); };
    formula.setTitle("Custom transfer formula");
    formula.setMultiLine(true, false);
    formula.setReturnKeyStartsNewLine(true);
    formula.setInputRestrictions(65536);
    formula.setFont(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 15, juce::Font::plain));
    formula.onTextChange = [this]
    {
        processor.editShape([this](ShapeSettings& shape) { shape.expression = formula.getText().toStdString(); });
    };
    quality.setTitle("Oversampling");
    quality.addItem("1× oversampling", 1);
    quality.addItem("4× oversampling", 4);
    quality.onChange = [this]
    {
        processor.editShape([this](ShapeSettings& shape) { shape.oversampling = quality.getSelectedId(); });
    };
    resetButton.onClick = [this]
    {
        processor.editShape([](ShapeSettings& shape)
        {
            if (shape.curve == "custom")
            {
                for (auto& row : shape.customParameters)
                    row = {row.name, std::clamp(row.value, -10.0, 10.0)};
            }
            else
                shape.builtinParameters.erase(shape.curve);
        });
    };

    for (auto* slider : {&drive, &mix})
    {
        slider->setSliderStyle(juce::Slider::LinearHorizontal);
        slider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 64, 25);
    }
    drive.setTitle("Input Drive");
    mix.setTitle("Mix");

    for (juce::Component* child : std::initializer_list<juce::Component*>{
        &title, &enable, &dc, &curve, &formulaCaption, &counter, &formulaDisplay, &formula,
        &status, &quality, &resetButton, &driveCaption, &mixCaption, &drive, &mix,
        &coefficientsCaption, graph.get(), &viewport})
        addAndMakeVisible(child);

    viewport.setViewedComponent(&rowList, false);
    viewport.setScrollBarsShown(true, false);

    bypassAttachment = std::make_unique<juce::ParameterAttachment>(processor.bypassParameter(),
        [this](float value) { enable.setToggleState(value < 0.5f, juce::dontSendNotification); });
    bypassAttachment->sendInitialUpdate();
    enable.onClick = [this]
    {
        bypassAttachment->setValueAsCompleteGesture(enable.getToggleState() ? 0.0f : 1.0f);
    };
    driveAttachment = std::make_unique<juce::SliderParameterAttachment>(processor.driveParameter(), drive);
    mixAttachment = std::make_unique<juce::SliderParameterAttachment>(processor.mixParameter(), mix);
    dcAttachment = std::make_unique<juce::ButtonParameterAttachment>(processor.dcParameter(), dc);
    drive.setTextValueSuffix(" dB");
    mix.setTextValueSuffix(" %");

    setResizable(true, true);
    setResizeLimits(680, 460, 1420, 940);
    setSize(860, 557);
    timerCallback();
    startTimerHz(24);
}

Editor::~Editor()
{
    stopTimer();
    viewport.setViewedComponent(nullptr, false);
    setLookAndFeel(nullptr);
}

void Editor::showCurves()
{
    juce::Component::SafePointer<Editor> safe(this);
    auto menu = std::make_unique<CurvePicker>([safe](std::string id)
    {
        if (safe)
        {
            safe->processor.editShape([&](ShapeSettings& shape) { shape.curve = id; });
            safe->timerCallback();
        }
    });
    auto& callout = juce::CallOutBox::launchAsynchronously(std::move(menu), curve.getScreenBounds(), nullptr);
    callout.setDismissalMouseClicksAreAlwaysConsumed(true);
}

void Editor::timerCallback() { updateView(processor.view()); }

void Editor::updateView(const Processor::View& view)
{
    const bool custom = view.shape.curve == "custom";
    if (displayedEdit != view.edit)
    {
        displayedEdit = view.edit;
        const auto* selected = findBuiltin(view.shape.curve);
        curve.setButtonText((custom ? juce::String("Custom") : label(selected->title)) + "  ▾");
        quality.setSelectedId(view.shape.oversampling, juce::dontSendNotification);
        formula.setVisible(custom);
        counter.setVisible(custom);
        formulaDisplay.setVisible(!custom);
        if (custom)
        {
            const auto draft = label(view.shape.expression);
            if (formula.getText() != draft)
                formula.setText(draft, false);
            const auto units = draft.toUTF16().sizeInBytes() / 2 - 1;
            counter.setText(juce::String(int(units)) + " / 512", juce::dontSendNotification);
            counter.setColour(juce::Label::textColourId, units > 512 ? errorColour : muted);
        }
        else
            formulaDisplay.setText(label(selected->formula), juce::dontSendNotification);

        const auto rows = activeRows(view.shape);
        std::vector<std::string> updatedNames;
        for (const auto& row : rows)
            updatedNames.push_back(row.name);
        if (names != updatedNames || lastCurve != view.shape.curve)
        {
            coefficients.clear();
            names = std::move(updatedNames);
            lastCurve = view.shape.curve;
            for (const auto& row : rows)
            {
                auto coefficient = std::make_unique<Coefficient>(*this, row, lastCurve);
                rowList.addAndMakeVisible(*coefficient);
                coefficients.push_back(std::move(coefficient));
            }
            viewport.setViewPosition(0, 0);
        }
        for (size_t i = 0; i < rows.size(); ++i)
            coefficients[i]->sync(rows[i]);
        resetButton.setEnabled(!rows.empty() && (!custom || view.syntaxError.empty()));
        resetButton.setTitle(custom ? "Reset custom parameter ranges" : "Reset curve coefficients");
        layoutRows();
    }

    if (displayedValidation != view.validated)
    {
        displayedValidation = view.validated;
        graph->update(view.preview);
    }
    const bool isError = view.requested == view.validated && !view.preview.valid();
    const auto info = isError ? label(view.preview.error) + " Dry bypass."
                    : view.requested != view.validated ? juce::String("Validating formula…")
                    : view.audible != view.validated && !processor.bypassParameter().get()
                        ? juce::String("Curve update pending…") : juce::String{};
    if (status.getText() != info)
    {
        status.setColour(juce::Label::textColourId, isError ? errorColour : muted);
        status.setText(info, juce::dontSendNotification);
    }
}

void Editor::layoutRows()
{
    const int width = viewport.getMaximumVisibleWidth();
    int y = 0;
    for (auto& coefficient : coefficients)
    {
        coefficient->setBounds(0, y, width, coefficient->height());
        y += coefficient->height();
    }
    rowList.setSize(width, y);
}

void Editor::paint(juce::Graphics& g) { g.fillAll(background); }

void Editor::resized()
{
    auto area = getLocalBounds().reduced(20, 14);
    auto header = area.removeFromTop(41);
    title.setBounds(header.removeFromLeft(200));
    enable.setBounds(header.removeFromRight(85));
    quality.setBounds(header.removeFromRight(161).reduced(3, 6));
    area.removeFromTop(12);
    auto global = area.removeFromBottom(48);
    dc.setBounds(global.removeFromRight(103).reduced(0, 5));
    auto driveArea = global.removeFromLeft(global.getWidth() / 2).reduced(0, 1);
    driveCaption.setBounds(driveArea.removeFromTop(15));
    drive.setBounds(driveArea);
    global.removeFromLeft(14);
    mixCaption.setBounds(global.removeFromTop(15));
    mix.setBounds(global);
    area.removeFromBottom(10);
    auto left = area.removeFromLeft(int(area.getWidth() * 0.55));
    area.removeFromLeft(18);
    curve.setBounds(left.removeFromTop(35));
    left.removeFromTop(5);
    auto formulaHeading = left.removeFromTop(19);
    counter.setBounds(formulaHeading.removeFromRight(95));
    formulaCaption.setBounds(formulaHeading);
    const auto formulaArea = left.removeFromTop(57);
    formula.setBounds(formulaArea);
    formulaDisplay.setBounds(formulaArea.reduced(1, 0));
    left.removeFromTop(7);
    status.setBounds(left.removeFromBottom(38));
    graph->setBounds(left);
    auto cap = area.removeFromTop(35);
    resetButton.setBounds(cap.removeFromRight(65).reduced(0, 4));
    coefficientsCaption.setBounds(cap);
    viewport.setBounds(area);
    layoutRows();
}
}
