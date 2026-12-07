#pragma once

#include "dsp/Engine.h"
#include <optional>

namespace mathshaper
{
struct State
{
    ShapeSettings shape;
    Controls controls;
};

juce::MemoryBlock encodeState(const State& state);
std::optional<State> decodeState(const void* data, int size);
}
