#include "Expression.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <locale>
#include <numbers>
#include <sstream>
#include <stdexcept>

namespace mathshaper
{
namespace
{
constexpr double pi = std::numbers::pi_v<double>;
using Unary = double (*)(double);
using Binary = double (*)(double, double);
struct Function
{
    std::string_view name;
    int minimum;
    int maximum;
    Unary unary = nullptr;
    Binary binary = nullptr;
};

double tangent(double value)
{
    if (std::abs(std::fmod(value, pi)) == pi / 2)
        throw std::runtime_error("Tangent is undefined at this input.");
    return std::tan(value);
}

double jsRound(double value)
{
    const auto floor = std::floor(value);
    const auto rounded = value - floor >= 0.5 ? floor + 1 : floor;
    return rounded == 0 ? std::copysign(0.0, value) : rounded;
}

constexpr Function functions[] = {
    { "sin", 1, 1, std::sin }, { "cos", 1, 1, std::cos }, { "tan", 1, 1, tangent },
    { "asin", 1, 1, std::asin }, { "acos", 1, 1, std::acos }, { "atan", 1, 1, std::atan },
    { "tanh", 1, 1, std::tanh }, { "sinh", 1, 1, std::sinh }, { "cosh", 1, 1, std::cosh },
    { "sqrt", 1, 1, std::sqrt }, { "abs", 1, 1, std::fabs },
    { "sign", 1, 1, [](double x) { return x == 0 ? x : std::copysign(1.0, x); } },
    { "exp", 1, 1, std::exp }, { "log", 1, 1, std::log }, { "log10", 1, 1, std::log10 },
    { "floor", 1, 1, std::floor }, { "ceil", 1, 1, std::ceil }, { "round", 1, 1, jsRound },
    { "pow", 2, 2, nullptr, std::pow }, { "atan2", 2, 2, nullptr, std::atan2 },
    { "min", 1, 256 }, { "max", 1, 256 }, { "clamp", 3, 3 }
};

constexpr std::string_view reserved[] = {
    "constructor", "__defineGetter__", "__defineSetter__", "hasOwnProperty", "__lookupGetter__", "__lookupSetter__", "isPrototypeOf",
    "propertyIsEnumerable", "toString", "valueOf", "__proto__", "toLocaleString", "length", "name",
    "apply", "bind", "call", "arguments", "caller", "prototype", "callee",
    "x", "y", "T", "PI", "E", "Math", "Date",
    "Infinity", "NaN", "undefined", "eval", "Function", "globalThis", "window",
    "document", "global", "process", "require", "import", "this", "new",
    "return", "function", "class", "delete", "typeof", "void", "instanceof",
    "in", "of", "await", "async", "yield", "let", "const",
    "var", "if", "else", "for", "while", "do", "switch",
    "case", "break", "continue", "try", "catch", "finally", "throw",
    "default", "export", "extends", "super", "null", "true", "false",
    "with", "debugger", "time", "random", "enum", "implements", "interface",
    "package", "private", "protected", "public", "static", "performance", "setTimeout",
    "setInterval", "seq", "wform", "stowform", "integer", "saw_wform", "revsaw_wform",
    "triangle_wform"
};

bool alphabetic(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}

bool digit(char c) { return c >= '0' && c <= '9'; }

auto findFunction(std::string_view name)
{
    return std::find_if(std::begin(functions), std::end(functions),
                        [name](const auto& function) { return function.name == name; });
}

bool whitespace(unsigned int c)
{
    return c == ' ' || (c >= 9 && c <= 13) || c == 0xa0 || c == 0x1680
        || (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029
        || c == 0x202f || c == 0x205f || c == 0x3000 || c == 0xfeff;
}

std::string toParserText(std::string_view source)
{
    std::string text;
    for (size_t i = 0; i < source.size();)
    {
        const auto first = static_cast<unsigned char>(source[i++]);
        unsigned int codePoint = first;
        if (first >= 128)
        {
            int extra = first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
            codePoint = first & (0x7fu >> (extra + 1));
            if (first < 0xc2 || first > 0xf4 || i + extra > source.size())
                throw std::runtime_error("Invalid UTF-8 in formula.");
            const auto minimum = extra == 1 ? 0x80u : extra == 2 ? 0x800u : 0x10000u;
            while (extra-- > 0)
            {
                const auto next = static_cast<unsigned char>(source[i++]);
                if ((next & 0xc0) != 0x80)
                    throw std::runtime_error("Invalid UTF-8 in formula.");
                codePoint = (codePoint << 6) | (next & 0x3f);
            }
            if (codePoint < minimum || codePoint > 0x10ffff
                || (codePoint >= 0xd800 && codePoint <= 0xdfff))
                throw std::runtime_error("Invalid UTF-8 in formula.");
        }
        text.push_back(whitespace(codePoint) ? ' ' : codePoint < 128 ? char(codePoint) : '\x7f');
        if (codePoint >= 0x10000)
            text.push_back('\x7f');
        if (text.size() > 512)
            throw std::runtime_error("Formula exceeds 512 characters.");
    }
    return text;
}

double finite(double result)
{
    if (!std::isfinite(result))
        throw std::runtime_error("Expected a finite number value.");
    return result;
}

double extremum(double left, double right, bool minimum)
{
    if (left == 0 && right == 0)
    {
        const bool negative = minimum ? std::signbit(left) || std::signbit(right)
                                      : std::signbit(left) && std::signbit(right);
        return negative ? -0.0 : 0.0;
    }
    return minimum ? std::min(left, right) : std::max(left, right);
}
}

bool isParameterName(std::string_view name)
{
    return !name.empty() && name.size() <= 32 && alphabetic(name.front())
        && std::all_of(name.begin(), name.end(), [](char c) { return alphabetic(c) || digit(c); })
        && std::find(std::begin(reserved), std::end(reserved), name) == std::end(reserved)
        && findFunction(name) == std::end(functions);
}

class Parser
{
public:
    Parser(Expression& target, std::string_view source) : result(target), text(toParserText(source)) {}

    void parse()
    {
        if (peek() == 'y')
        {
            const auto start = position++;
            if (peek() == '=')
                ++position;
            else
                position = start;
        }
        if (peek() == end)
            fail("Formula is empty.");
        expression(1, 0);
        if (peek() != end)
            fail("Unexpected token.");
    }

private:
    using Op = Expression::Op;
    static constexpr int end = -1;
    Expression& result;
    std::string text;
    size_t position = 0;

    int peek()
    {
        while (position < text.size() && text[position] == ' ')
            ++position;
        return position == text.size() ? end : static_cast<unsigned char>(text[position]);
    }

    [[noreturn]] void fail(std::string reason) const
    {
        throw std::runtime_error(reason + " (character " + std::to_string(position + 1) + ")");
    }

    int emit(Expression::Instruction instruction, int height)
    {
        if (result.code.size() == 256)
            fail("Formula exceeds 256 nodes.");
        if (height > 32)
            fail("Formula exceeds depth 32.");
        result.code.push_back(instruction);
        return height;
    }

    int expression(int minimum, int depth)
    {
        auto height = primary(depth);
        while (true)
        {
            const int symbol = peek();
            const int precedence = symbol == '^' ? 3
                                 : symbol == '*' || symbol == '/' || symbol == '%' ? 2
                                 : symbol == '+' || symbol == '-' ? 1 : 0;
            if (precedence < minimum)
                return height;
            ++position;
            const auto other = expression(precedence + (symbol == '^' ? 0 : 1), depth + 1);
            const auto op = symbol == '+' ? Op::add : symbol == '-' ? Op::subtract
                          : symbol == '*' ? Op::multiply : symbol == '/' ? Op::divide
                          : symbol == '%' ? Op::remainder : Op::power;
            height = emit({op}, 1 + std::max(height, other));
        }
    }

    int primary(int depth)
    {
        if (depth > 32)
            fail("Formula exceeds depth 32.");
        const int symbol = peek();
        if (symbol == '+' || symbol == '-')
        {
            ++position;
            const int height = primary(depth + 1);
            return emit({symbol == '-' ? Op::negate : Op::positive}, height + 1);
        }
        if (symbol == '(')
        {
            ++position;
            const int height = expression(1, depth + 1);
            close();
            return height;
        }
        if (symbol == '.' || (symbol != end && digit(char(symbol))))
            return number();
        if (symbol != end && alphabetic(char(symbol)))
            return identifier(depth);
        fail("Expected a number, name or parenthesis.");
    }

    void close()
    {
        if (peek() != ')')
            fail("Expected ')'.");
        ++position;
    }

    int number()
    {
        const auto start = position;
        const auto consumeDigits = [&]
        {
            const auto from = position;
            while (position < text.size() && digit(text[position]))
                ++position;
            return position != from;
        };
        bool hasDigits = consumeDigits();
        if (position < text.size() && text[position] == '.')
        {
            ++position;
            hasDigits = consumeDigits() || hasDigits;
        }
        if (!hasDigits)
            fail("Invalid number.");
        if (position < text.size() && (text[position] == 'e' || text[position] == 'E'))
        {
            ++position;
            if (position < text.size() && (text[position] == '+' || text[position] == '-'))
                ++position;
            if (!consumeDigits())
                fail("Invalid exponent.");
        }
        std::istringstream stream(text.substr(start, position - start));
        stream.imbue(std::locale::classic());
        double value = 0;
        if (!(stream >> value) || !std::isfinite(value))
            fail("Invalid number.");
        return emit({Op::constant, value}, 1);
    }

    int identifier(int depth)
    {
        const auto start = position++;
        while (position < text.size() && (alphabetic(text[position]) || digit(text[position])))
            ++position;
        const auto name = text.substr(start, position - start);
        if (name.size() > 32)
            fail("Identifier exceeds 32 characters.");
        if (peek() == '(')
        {
            const auto function = findFunction(name);
            if (function == std::end(functions))
                fail("Unknown function '" + name + "'.");
            ++position;
            int arguments = 0;
            int height = 0;
            if (peek() != ')')
            {
                do
                {
                    height = std::max(height, expression(1, depth + 1));
                    ++arguments;
                    if (peek() != ',')
                        break;
                    ++position;
                }
                while (true);
            }
            close();
            if (arguments < function->minimum || arguments > function->maximum)
                fail("Invalid arity for '" + name + "'.");
            return emit({Op::call, 0, int(function - std::begin(functions)), arguments}, height + 1);
        }
        if (name == "x")
            return emit({Op::input}, 1);
        if (name == "PI" || name == "E")
            return emit({Op::constant, name == "PI" ? pi : std::numbers::e_v<double>}, 1);
        if (!isParameterName(name))
            fail("Unknown identifier '" + name + "'.");
        const auto found = std::find(result.names.begin(), result.names.end(), name);
        const int index = int(found - result.names.begin());
        if (found == result.names.end())
        {
            if (result.names.size() == 16)
                fail("Formula exceeds 16 free parameters.");
            result.names.push_back(name);
        }
        return emit({Op::parameter, 0, index}, 1);
    }
};

Expression::Expression(std::string_view source) { Parser(*this, source).parse(); }

double Expression::evaluate(double input, const double* parameters) const
{
    finite(input);
    std::array<double, 256> stack;
    int size = 0;
    for (const auto& instruction : code)
    {
        switch (instruction.op)
        {
            case Op::constant: stack[size++] = instruction.number; break;
            case Op::input: stack[size++] = input; break;
            case Op::parameter:
                if (parameters == nullptr)
                    throw std::runtime_error("Missing formula parameter.");
                stack[size++] = finite(parameters[instruction.operand]);
                break;
            case Op::positive: break;
            case Op::negate: stack[size - 1] = -stack[size - 1]; break;
            case Op::call:
            {
                const auto& function = functions[instruction.operand];
                size -= instruction.arguments;
                const double* args = stack.data() + size;
                double value = args[0];
                if (function.unary)
                    value = function.unary(value);
                else if (function.binary)
                    value = function.binary(value, args[1]);
                else if (function.name == "clamp")
                {
                    if (args[1] > args[2])
                        throw std::runtime_error("Invalid clamp bounds.");
                    value = extremum(args[2], extremum(args[1], value, false), true);
                }
                else
                    for (int i = 1; i < instruction.arguments; ++i)
                        value = extremum(value, args[i], function.name == "min");
                stack[size++] = finite(value);
                break;
            }
            default:
            {
                const auto right = stack[--size];
                const auto left = stack[size - 1];
                double value = 0;
                switch (instruction.op)
                {
                    case Op::add: value = left + right; break;
                    case Op::subtract: value = left - right; break;
                    case Op::multiply: value = left * right; break;
                    case Op::divide:
                    case Op::remainder:
                        if (right == 0)
                            throw std::runtime_error("Division by zero.");
                        value = instruction.op == Op::divide ? left / right : std::fmod(left, right);
                        break;
                    case Op::power: value = std::pow(left, right); break;
                    default: break;
                }
                stack[size - 1] = finite(value);
                break;
            }
        }
    }
    return stack[0];
}
}
