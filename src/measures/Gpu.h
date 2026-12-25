#pragma once
#include "measures/Measure.h"
#include <functional>
#include <optional>
namespace argos
{
enum class Metric
{
    Usage,
    Memory,
    Temperature
};
struct Reading
{
    double value, maximum;
    bool process = false;
};
using Probe = std::function<std::optional<Reading>(Metric)>;
std::unique_ptr<Measure> MakeGpu(Metric, Probe, Probe);
std::unique_ptr<Measure> NativeGpu(Metric);
} // namespace argos
