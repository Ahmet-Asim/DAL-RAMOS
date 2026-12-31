#pragma once

#include <string>

enum class CompatibilityStatus
{
    Compatible,
    Incompatible
};

struct CompatibilityResult
{
    CompatibilityStatus status;
    std::string reason;
};