#include "State.h"

#include <limits>

namespace mathshaper
{
namespace
{
juce::String string(std::string_view value)
{
    return juce::String::fromUTF8(value.data(), int(value.size()));
}

bool boolean(const juce::var& value, bool fallback)
{
    return value.isBool() ? bool(value) : fallback;
}

double number(const juce::var& value, double fallback)
{
    if (value.isDouble() || value.isInt() || value.isInt64())
    {
        const auto n = double(value);
        if (std::isfinite(n))
            return n;
    }
    return fallback;
}

juce::var object() { return new juce::DynamicObject(); }

bool completeObject(std::string_view text)
{
    const auto beginning = text.find_first_not_of(" \r\n\t");
    const auto end = text.find_last_not_of(" \r\n\t");
    if (beginning == std::string_view::npos || text[beginning] != '{' || text[end] != '}')
        return false;

    int depth = 0;
    bool inString = false, escaped = false;
    for (size_t i = beginning; i <= end; ++i)
    {
        const char ch = text[i];
        if (inString)
        {
            if (escaped)
                escaped = false;
            else if (ch == '\\')
                escaped = true;
            else if (ch == '"')
                inString = false;
            continue;
        }

        if (ch == '{' || ch == '[')
        {
            if (++depth > 16)
                return false;
        }
        else if (ch == '}' || ch == ']')
        {
            if (--depth == 0)
                return i == end;
        }
        else if (ch == '"')
            inString = true;
    }
    return false;
}
}

juce::MemoryBlock encodeState(const State& state)
{
    auto root = object();
    auto waveshaper = object();
    juce::Array<juce::var> custom;
    for (const auto& row : state.shape.customParameters)
    {
        auto value = object();
        value.getDynamicObject()->setProperty("name", string(row.name));
        value.getDynamicObject()->setProperty("value", row.value);
        value.getDynamicObject()->setProperty("min", row.minimum);
        value.getDynamicObject()->setProperty("max", row.maximum);
        value.getDynamicObject()->setProperty("step", row.step);
        custom.add(value);
    }
    auto builtins = object();
    for (const auto& [id, values] : state.shape.builtinParameters)
    {
        auto entry = object();
        for (const auto& [name, value] : values)
            entry.getDynamicObject()->setProperty(string(name), value);
        builtins.getDynamicObject()->setProperty(string(id), entry);
    }
    auto* fields = waveshaper.getDynamicObject();
    fields->setProperty("enabled", !state.controls.bypass);
    fields->setProperty("curve", string(state.shape.curve));
    fields->setProperty("expression", string(state.shape.expression));
    fields->setProperty("customParameters", custom);
    fields->setProperty("builtinParameters", builtins);
    fields->setProperty("inputDriveDb", double(state.controls.driveDb));
    fields->setProperty("mix", double(state.controls.mix));
    fields->setProperty("dcBlock", state.controls.dcBlock);
    root.getDynamicObject()->setProperty("schemaVersion", 1);
    root.getDynamicObject()->setProperty("waveshaper", waveshaper);
    root.getDynamicObject()->setProperty("oversampling", state.shape.oversampling);
    auto encoded = juce::JSON::toString(root, true, 23);
    return {encoded.toRawUTF8(), encoded.getNumBytesAsUTF8()};
}

std::optional<State> decodeState(const void* data, int size)
{
    if (!data || size <= 0 || size > 1024 * 1024)
        return {};
    const auto* utf8 = static_cast<const char*>(data);
    const std::string_view input(utf8, size_t(size));
    if (input.find('\0') != std::string_view::npos || !completeObject(input)
        || !juce::CharPointer_UTF8::isValidString(utf8, size))
        return {};
    juce::var root;
    if (juce::JSON::parse(juce::String::fromUTF8(utf8, size), root).failed()
        || !root.isObject()
        || (root.hasProperty("schemaVersion") && number(root["schemaVersion"], -1) != 1))
        return {};
    const auto w = root["waveshaper"];
    if (root.hasProperty("waveshaper") && !w.isObject())
        return {};

    State state;
    state.shape.oversampling = number(root["oversampling"], 4) == 1 ? 1 : 4;
    const auto curve = w["curve"].toString().toStdString();
    if (curve == "custom" || findBuiltin(curve))
        state.shape.curve = curve;
    if (w["expression"].isString())
        state.shape.expression = w["expression"].toString().toStdString();
    if (const auto custom = w["customParameters"]; custom.isArray())
    {
        std::vector<ParameterRow> rows;
        for (const auto& row : *custom.getArray())
        {
            if (!row.isObject() || !row["name"].isString())
                continue;
            rows.push_back({ row["name"].toString().toStdString(), number(row["value"], 1),
                             number(row["min"], -10), number(row["max"], 10),
                             number(row["step"], std::numeric_limits<double>::quiet_NaN()) });
        }
        state.shape.customParameters = normalizedRows(rows);
    }
    const auto overrides = w["builtinParameters"];
    for (const auto& definition : builtins())
    {
        const auto values = overrides[juce::Identifier(string(definition.id))];
        if (!values.isObject())
            continue;
        auto& entry = state.shape.builtinParameters[std::string(definition.id)];
        for (const auto& row : definition.parameters)
        {
            auto value = std::clamp(number(values[juce::Identifier(string(row.name))], row.value),
                                    row.minimum, row.maximum);
            entry.emplace(row.name, row.step == 1 ? std::round(value) : value);
        }
    }
    state.controls.bypass = !boolean(w["enabled"], false);
    state.controls.driveDb = float(std::clamp(number(w["inputDriveDb"], 0), -24.0, 36.0));
    state.controls.mix = float(std::clamp(number(w["mix"], 100), 0.0, 100.0));
    state.controls.dcBlock = boolean(w["dcBlock"], true);
    reconcileCustom(state.shape);
    return state;
}
}
