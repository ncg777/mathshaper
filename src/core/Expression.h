#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace mathshaper
{
bool isParameterName(std::string_view name);

class Expression
{
public:
    explicit Expression(std::string_view source);
    const std::vector<std::string>& parameters() const { return names; }
    double evaluate(double input, const double* parameters) const;

private:
    friend class Parser;
    enum class Op { constant, input, parameter, negate, positive, add, subtract, multiply,
                    divide, remainder, power, call };
    struct Instruction
    {
        Op op;
        double number = 0;
        int operand = 0;
        int arguments = 0;
    };

    std::vector<Instruction> code;
    std::vector<std::string> names;
};
}
