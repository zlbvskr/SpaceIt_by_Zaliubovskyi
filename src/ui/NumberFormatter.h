// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include <string>
#include <string_view>

namespace spaceit::ui
{
class NumberFormatter
{
  public:
    [[nodiscard]] static std::string formatPercent(double value);
    [[nodiscard]] static std::string formatDb(double value);
    [[nodiscard]] static std::string formatDbfs(double value);
    [[nodiscard]] static std::string formatTimeMs(double ms);
    [[nodiscard]] static std::string formatFrequencyHz(double hz);
    [[nodiscard]] static std::string formatPlain(double value);
    [[nodiscard]] static std::string formatParameter(std::string_view parameterId, double value);
};
} // namespace spaceit::ui
