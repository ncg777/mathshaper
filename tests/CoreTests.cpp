#include "core/Curve.h"
#include "core/Expression.h"

#include <bit>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace mathshaper;

void expect(bool condition, const std::string& failure)
{
    if (!condition)
        throw std::runtime_error(failure);
}

float readFloat(std::istream& stream)
{
    uint32_t bits = 0;
    for (int shift = 0; shift < 32; shift += 8)
    {
        const int byte = stream.get();
        expect(byte != EOF, "Incomplete fixture");
        bits |= uint32_t(byte) << shift;
    }
    return std::bit_cast<float>(bits);
}

int main(int argc, char** argv)
try
{
    expect(argc == 2, "Expected fixture directory");
    std::ifstream expected(std::filesystem::path(argv[1]) / "lookup-le.f32", std::ios::binary);
    expect(bool(expected), "Missing LUT fixtures");
    expect(builtins().size() == 33, "Catalogue size");
    for (const auto& entry : builtins())
    {
        for (int mode = 0; mode < 3; ++mode)
        {
            ShapeSettings settings;
            settings.curve = entry.id;
            for (const auto& row : entry.parameters)
                settings.builtinParameters[settings.curve][row.name] =
                    mode == 0 ? row.value : mode == 1 ? row.minimum : row.maximum;
            const auto result = buildCurve(curveKey(settings));
            expect(result.valid(), result.error);
            for (size_t i = 0; i < result.table.size(); ++i)
                expect(std::abs(result.table[i] - readFloat(expected)) <= 2e-6f,
                       settings.curve + " mode " + std::to_string(mode) + " bin " + std::to_string(i));
        }
    }
    expect(expected.peek() == EOF, "Unread LUT fixtures");
    expect(Expression("-2^2").evaluate(0, nullptr) == 4, "Unary precedence");
    expect(Expression("2^3^2").evaluate(0, nullptr) == 512, "Exponent associativity");
    expect(Expression("-5%3").evaluate(0, nullptr) == -2, "Remainder");
    expect(Expression("round(-1.5)").evaluate(0, nullptr) == -1, "JS negative tie");
    expect(std::signbit(Expression("round(-.5)").evaluate(0, nullptr)), "Signed zero");
    expect(Expression("1e-2+.5+2.").evaluate(0, nullptr) == 2.51, "Decimal literals");
    expect(Expression(" y = min(gain, offset, gain)").parameters() == std::vector<std::string>{"gain", "offset"},
           "Parameter ordering");
    for (const auto* input : {"1/x", "1/(x-1/4096)", "sqrt(x)", "exp(1000)*0", "tan(PI/2)",
                              "Y=x", "x.x", "constructor", "unknown(x)", "min()", "sin(1,2)",
                              "clamp(x,1,0)", "pow(-1,0.5)", "1%0", "log(0)", "1e309"})
        expect(!buildCurve({"custom", input, {}}).valid(), std::string("Accepted ") + input);
    expect(!buildCurve({"custom", std::string(513, 'x'), {}}).valid(), "Length limit");
    expect(!buildCurve({"custom", std::string(33, '(') + "x" + std::string(33, ')'), {}}).valid(), "Depth limit");
    expect(!buildCurve({"custom", "a+b+c+d+e+f+g+h+i+j+k+l+m+n+o+p+q", {}}).valid(), "Parameter limit");

    ShapeSettings custom;
    custom.curve = "custom";
    custom.expression = "sin(k*x)+bias";
    expect(reconcileCustom(custom).empty(), "Custom setup");
    expect(custom.customParameters.size() == 2 && custom.customParameters[0].maximum == 32,
           "Preserve existing range");
    custom.expression = "sin(";
    expect(!reconcileCustom(custom).empty() && custom.customParameters.size() == 2, "Retain error rows");
    custom.expression = "0.25*x";
    expect(reconcileCustom(custom).empty() && custom.customParameters.empty(), "Remove old rows");
    const auto result = buildCurve(curveKey(custom));
    expect(lookup(result.table, 4) == .25, "Hold endpoint");
    expect(lookup(result.table, .5001) == .5001 * .25, "Interpolate");
    return 0;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
