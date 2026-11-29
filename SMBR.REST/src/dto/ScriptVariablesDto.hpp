#pragma once

#include "oatpp/Types.hpp"
#include "SMBR/IScheduler.hpp"
#include "SMBR/Exceptions.hpp"
#include <cmath>

using ScriptVariablesDto = oatpp::Fields<oatpp::Float64>;

inline ScriptVariablesDto scriptVariablesToDto(const ScriptVariables & variables) {
    auto result = ScriptVariablesDto::createShared();
    for (const auto & [name, value] : variables) {
        result->emplace_back(name, value);
    }
    return result;
}

inline ScriptVariables scriptVariablesFromDto(const ScriptVariablesDto & variables) {
    ScriptVariables result;
    if (variables) {
        for (const auto & [name, value] : *variables) {
            if (!name || !value || !std::isfinite(*value)) {
                throw ArgumentException("Script variables must have names and finite numeric values");
            }
            result.emplace(*name, *value);
        }
    }
    return result;
}
