#include "Curve.h"
#include "Expression.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace mathshaper
{
namespace
{
constexpr double pi = std::numbers::pi_v<double>;

// Ported from GateRunner's MIT-licensed waveshaper registry. See LICENSE-GATERUNNER.
const Builtin catalogue[] = {
    { "sine-fold", "Sine Fold", "Sine", "sin(k*x)",
      { { "k", pi / 2, 0.1, 32, 0.01 } } },
    { "sine-phase", "Sine Phase", "Sine", "sin(k*x+p)",
      { { "k", pi / 2, 0.1, 32, 0.01 }, { "p", 0, -pi, pi, 0.01 } } },
    { "cosine-bend", "Cosine Bend", "Sine", "cos(k*x+p)",
      { { "k", pi / 2, 0.1, 32, 0.01 }, { "p", 0, -pi, pi, 0.01 } } },
    { "nested-sine", "Nested Sine", "Sine", "sin(a*sin(b*x))",
      { { "a", 2, 0.1, 16, 0.01 }, { "b", 2, 0.1, 16, 0.01 } } },
    { "sine-phase-modulation", "Sine Phase Modulation", "Sine", "sin(k*x+d*sin(h*x))",
      { { "k", pi / 2, 0.1, 32, 0.01 }, { "d", 1, 0, 8, 0.01 }, { "h", 3, 0.1, 16, 0.01 } } },
    { "dual-sine", "Dual Sine", "Sine", "(sin(a*x)+m*sin(b*x))/(1+abs(m))",
      { { "a", pi / 2, 0.1, 32, 0.01 }, { "b", pi, 0.1, 32, 0.01 }, { "m", 0.5, -1, 1, 0.01 } } },
    { "odd-harmonic-sine", "Odd Harmonic Sine", "Sine", "(sin(k*x)+m*sin(3*k*x))/(1+abs(m))",
      { { "k", pi / 2, 0.1, 10, 0.01 }, { "m", 0.3, -1, 1, 0.01 } } },
    { "even-harmonic-sine", "Even Harmonic Sine", "Sine", "(sin(k*x)+m*sin(2*k*x))/(1+abs(m))",
      { { "k", pi / 2, 0.1, 10, 0.01 }, { "m", 0.3, -1, 1, 0.01 } } },
    { "power-sine", "Power Sine", "Sine", "sin(k*sign(x)*abs(x)^p)",
      { { "k", pi / 2, 0.1, 32, 0.01 }, { "p", 2, 0.1, 8, 0.01 } } },
    { "damped-sine", "Damped Sine", "Sine", "sin(k*x)*exp(-d*x*x)",
      { { "k", 6, 0.1, 32, 0.01 }, { "d", 2, 0, 16, 0.01 } } },
    { "saturation", "Tanh Saturation", "Saturation", "tanh(k*x)",
      { { "k", 2, 0.1, 16, 0.01 } } },
    { "atan", "Arctangent", "Saturation", "(2/PI)*atan(k*x)",
      { { "k", 2, 0.1, 32, 0.01 } } },
    { "softsign", "Softsign", "Saturation", "k*x/(1+abs(k*x))",
      { { "k", 2, 0.1, 32, 0.01 } } },
    { "algebraic", "Algebraic", "Saturation", "k*x/sqrt(1+(k*x)^2)",
      { { "k", 2, 0.1, 32, 0.01 } } },
    { "exponential", "Exponential", "Saturation", "sign(x)*(1-exp(-k*abs(x)))",
      { { "k", 2, 0.1, 32, 0.01 } } },
    { "hard-clip", "Hard Clip", "Saturation", "clamp(k*x,-1,1)",
      { { "k", 2, 0.1, 32, 0.01 } } },
    { "triangle-fold", "Triangle Fold", "Fold and Rectify", "(2/PI)*asin(sin(k*x))",
      { { "k", pi / 2, 0.1, 32, 0.01 } } },
    { "saw-wrap", "Saw Wrap", "Fold and Rectify", "2*((k*x+1)/2-floor((k*x+1)/2))-1",
      { { "k", 2, 0.1, 16, 0.01 } } },
    { "reverse-saw-wrap", "Reverse Saw Wrap", "Fold and Rectify", "-(2*((k*x+1)/2-floor((k*x+1)/2))-1)",
      { { "k", 2, 0.1, 16, 0.01 } } },
    { "full-rectifier", "Full Rectifier", "Fold and Rectify", "abs(x)",
      {} },
    { "half-rectifier", "Half Rectifier", "Fold and Rectify", "max(0,x)",
      {} },
    { "staircase", "Staircase", "Fold and Rectify", "round(n*x)/n",
      { { "n", 8, 1, 64, 1 } } },
    { "signed-power", "Signed Power", "Polynomial", "sign(x)*abs(x)^p",
      { { "p", 2, 0.1, 8, 0.01 } } },
    { "cubic-bend", "Cubic Bend", "Polynomial", "x-a*x^3",
      { { "a", 0.5, -2, 2, 0.01 } } },
    { "quintic-bend", "Quintic Bend", "Polynomial", "x-a*x^3+b*x^5",
      { { "a", 1, -2, 2, 0.01 }, { "b", 0.5, -2, 2, 0.01 } } },
    { "asymmetric-power", "Asymmetric Power", "Polynomial", "x >= 0 ? x^p : -abs(x)^q",
      { { "p", 2, 0.1, 8, 0.01 }, { "q", 1, 0.1, 8, 0.01 } } },
    { "chebyshev", "Chebyshev", "Polynomial", "T_n(x); T_0=1, T_1=x, T_n=2*x*T_(n-1)-T_(n-2)",
      { { "n", 3, 2, 12, 1 } } },
    { "polynomial-blend", "Polynomial Blend", "Polynomial", "x+a*x^2+b*x^3",
      { { "a", 0.25, -2, 2, 0.01 }, { "b", -0.5, -2, 2, 0.01 } } },
    { "gaussian", "Gaussian", "Bell", "exp(-k*x*x)",
      { { "k", 4, 0.1, 32, 0.01 } } },
    { "rational-bell", "Rational Bell", "Bell", "1/(1+k*x*x)",
      { { "k", 4, 0.1, 32, 0.01 } } },
    { "sinc", "Sinc", "Bell", "x == 0 ? 1 : sin(k*x)/(k*x)",
      { { "k", pi, 0.1, 32, 0.01 } } },
    { "smooth-bump", "Smooth Bump", "Bell", "abs(x) < 1 ? exp(1-1/(1-x*x)) : 0",
      {} },
    { "identity", "Identity", "Basic", "x",
      {} },
};

double finiteOr(double value, double fallback)
{
    return std::isfinite(value) ? value : fallback;
}
}

ShapeSettings::ShapeSettings() : customParameters(catalogue[0].parameters) {}

std::span<const Builtin> builtins() { return catalogue; }

const Builtin* findBuiltin(std::string_view id)
{
    const auto found = std::ranges::find(catalogue, id, &Builtin::id);
    return found == std::end(catalogue) ? nullptr : found;
}

std::vector<ParameterRow> normalizedRows(std::span<const ParameterRow> rows)
{
    std::vector<ParameterRow> result;
    for (auto row : rows)
    {
        if (!isParameterName(row.name) || std::ranges::find(result, row.name, &ParameterRow::name) != result.end())
            continue;
        row.minimum = std::clamp(finiteOr(row.minimum, -10), -1.0e6, 1.0e6);
        row.maximum = std::clamp(finiteOr(row.maximum, 10), -1.0e6, 1.0e6);
        if (row.minimum >= row.maximum)
        {
            row.minimum = -10;
            row.maximum = 10;
        }
        const double span = row.maximum - row.minimum;
        if (!std::isfinite(row.step) || row.step <= 0 || row.step > span)
            row.step = std::min(0.01, span);
        row.step = std::min(row.step, 1.0e6);
        row.value = std::clamp(finiteOr(row.value, 1), row.minimum, row.maximum);
        result.push_back(std::move(row));
        if (result.size() == 16)
            break;
    }
    return result;
}

std::string reconcileCustom(ShapeSettings& settings)
{
    try
    {
        const Expression expression(settings.expression);
        const auto previous = normalizedRows(settings.customParameters);
        std::vector<ParameterRow> rows;
        for (const auto& name : expression.parameters())
        {
            const auto found = std::ranges::find(previous, name, &ParameterRow::name);
            rows.push_back(found != previous.end() ? *found : ParameterRow{name});
        }
        settings.customParameters = std::move(rows);
        return {};
    }
    catch (const std::runtime_error& error)
    {
        return error.what();
    }
}

std::vector<ParameterRow> activeRows(const ShapeSettings& settings)
{
    if (settings.curve == "custom")
        return settings.customParameters;
    auto rows = findBuiltin(settings.curve)->parameters;
    if (const auto overrides = settings.builtinParameters.find(settings.curve);
        overrides != settings.builtinParameters.end())
    {
        for (auto& row : rows)
        {
            if (const auto value = overrides->second.find(row.name); value != overrides->second.end())
                row.value = std::clamp(finiteOr(value->second, row.value), row.minimum, row.maximum);
            if (row.step == 1)
                row.value = std::round(row.value);
        }
    }
    return rows;
}

CurveKey curveKey(const ShapeSettings& settings)
{
    CurveKey key{settings.curve, settings.curve == "custom" ? settings.expression : "", {}};
    for (const auto& row : activeRows(settings))
        key.values.emplace(row.name, row.value);
    return key;
}

CurveResult buildCurve(const CurveKey& key)
{
    CurveResult result;
    double x = -1;
    try
    {
        const auto probe = [&](auto&& evaluator)
        {
            for (int j = 0; j <= 8192; ++j)
            {
                x = (j - 4096) / 4096.0;
                const double value = evaluator(x);
                if (!std::isfinite(value))
                    throw std::runtime_error("Expected a finite number value.");
                if (j % 2 == 0)
                    result.table[size_t(j / 2)] = static_cast<float>(std::clamp(value, -1.0, 1.0));
            }
        };

        if (key.id == "asymmetric-power")
            probe([&](double v) { return v >= 0 ? std::pow(v, key.values.at("p"))
                                                 : -std::pow(std::abs(v), key.values.at("q")); });
        else if (key.id == "chebyshev")
        {
            const auto order = int(key.values.at("n"));
            probe([order](double v)
            {
                double previous = 1, current = v;
                for (int n = 2; n <= order; ++n)
                {
                    const double next = 2 * v * current - previous;
                    previous = current;
                    current = next;
                }
                return current;
            });
        }
        else if (key.id == "sinc")
        {
            const auto k = key.values.at("k");
            probe([k](double v) { return v == 0 ? 1.0 : std::sin(k * v) / (k * v); });
        }
        else if (key.id == "smooth-bump")
            probe([](double v) { return std::abs(v) < 1 ? std::exp(1 - 1 / (1 - v * v)) : 0.0; });
        else
        {
            const auto* builtin = findBuiltin(key.id);
            if (!builtin && key.id != "custom")
                return {{}, "Unknown curve."};
            Expression expression(builtin ? builtin->formula : std::string_view(key.expression));
            std::array<double, 16> values {};
            size_t index = 0;
            for (const auto& name : expression.parameters())
            {
                const auto value = key.values.find(name);
                values[index++] = value != key.values.end() ? value->second : 1.0;
            }
            try
            {
                probe([&](double v) { return expression.evaluate(v, values.data()); });
            }
            catch (const std::runtime_error& error)
            {
                result.error = std::string(error.what()) + " At x = "
                    + std::to_string(int(x * 4096)) + "/4096.";
            }
        }
    }
    catch (const std::exception& error)
    {
        result.error = error.what();
    }
    return result;
}

double lookup(const Table& table, double input) noexcept
{
    if (std::isnan(input))
        return 0;
    const auto position = (std::clamp(input, -1.0, 1.0) + 1) * 2048;
    const auto low = static_cast<size_t>(position);
    const auto high = std::min(low + 1, table.size() - 1);
    const double left = table[low];
    return left + (double(table[high]) - left) * (position - double(low));
}
}
