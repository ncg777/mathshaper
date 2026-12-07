#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mathshaper
{
struct ParameterRow
{
    std::string name;
    double value = 1;
    double minimum = -10;
    double maximum = 10;
    double step = 0.01;
    bool operator==(const ParameterRow&) const = default;
};

struct Builtin
{
    std::string_view id, title, group, formula;
    std::vector<ParameterRow> parameters;
};

using Values = std::map<std::string, double, std::less<>>;

struct ShapeSettings
{
    std::string curve = "sine-fold";
    std::string expression = "sin(k*x)";
    std::vector<ParameterRow> customParameters;
    std::map<std::string, Values, std::less<>> builtinParameters;
    int oversampling = 4;
    ShapeSettings();
    bool operator==(const ShapeSettings&) const = default;
};

struct CurveKey
{
    std::string id, expression;
    Values values;
    bool operator==(const CurveKey&) const = default;
};

using Table = std::array<float, 4097>;

struct CurveResult
{
    Table table {};
    std::string error;
    bool valid() const { return error.empty(); }
};

std::span<const Builtin> builtins();
const Builtin* findBuiltin(std::string_view id);
std::vector<ParameterRow> normalizedRows(std::span<const ParameterRow> rows);
std::string reconcileCustom(ShapeSettings& settings);
std::vector<ParameterRow> activeRows(const ShapeSettings& settings);
CurveKey curveKey(const ShapeSettings& settings);
CurveResult buildCurve(const CurveKey& key);
double lookup(const Table& table, double input) noexcept;
}
