// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (c) 2026 Roman Zaliubovskyi

#pragma once

#include <cstdio>
#include <exception>

namespace spaceit::test
{
template <typename Run> int runTest(Run run, const char *context = nullptr) noexcept
{
    try
    {
        return run();
    }
    catch (const std::exception &error)
    {
        if (context != nullptr && *context != '\0')
            std::fprintf(stderr, "%s: ", context);
        std::fprintf(stderr, "%s\n", error.what());
    }
    catch (...)
    {
        std::fputs("Unexpected exception in test\n", stderr);
    }
    return 1;
}
} // namespace spaceit::test
