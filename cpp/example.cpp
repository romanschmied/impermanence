// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Roman Schmied

#include "impermanent.hpp"

#include <chrono>
#include <iomanip>
#include <iostream>
#include <thread>

int main() {
    using impermanence::impermanent;
    using namespace std::chrono_literals;

    std::cout << std::fixed << std::setprecision(5);

    // 1. Automatic wall-clock mode: drop-in 1/f-noisy double over [timescale_min, timescale_max]
    impermanent<double> x(
        10.0,
        {
            .sigma = 0.1,
            .alpha = 1.0,
            .timescale_min = 100us,
            .timescale_max = 3h,
        }
    );
    std::cout << "Wall-clock 1/f variable (initialized to 10.0):\n";

    for (int i = 0; i < 4; ++i) {
        std::this_thread::sleep_for(40ms);
        std::cout << "  after " << (i + 1) * 40 << " ms: x = " << x << '\n';
    }

    x = 42.0; // re-pin at Clock::now()
    std::this_thread::sleep_for(40ms);
    x += 1.0;
    std::cout << "  after reset to 42.0 + 40 ms + 1.0: " << x << '\n';

    // 2. Explicit time_point timestamps (no sleeping, deterministic with seed)
    const auto epoch = std::chrono::steady_clock::time_point{};
    impermanent<double> sim(
        0.0,
        {
            .sigma = 0.1,
            .alpha = 1.0,
            .timescale_min = 1ms,
            .timescale_max = 1000s,
            .seed = 1234,
        },
        epoch
    );
    std::cout << "\nExplicit timestamps (1/f, seeded):\n";
    for (auto dt : {10ms, 50ms, 500ms, 5000ms}) {
        std::cout << "  t = " << std::setw(4) << dt.count() << " ms: sim = " << sim(epoch + dt)
                  << '\n';
    }

    // 3. Shared time_point across multiple variables (single Clock::now() call)
    const auto t0 = std::chrono::steady_clock::now();
    impermanent<double> a(
        1.0,
        {
            .sigma = 0.05,
            .alpha = 1.0,
            .timescale_min = 100us,
            .timescale_max = 3h,
        },
        t0
    );
    impermanent<double> b(
        2.0,
        {
            .sigma = 0.05,
            .alpha = 2.0,
            .timescale0 = 1s,
        },
        t0
    ); // exact Brownian (no timescale_min / timescale_max needed)
    std::this_thread::sleep_for(20ms);
    const auto now = std::chrono::steady_clock::now();
    std::cout << "\nShared time_point read: a(now) = " << a(now) << ", b(now) = " << b(now) << '\n';

    return 0;
}
