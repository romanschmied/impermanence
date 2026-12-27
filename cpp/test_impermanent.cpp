// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Roman Schmied

#include "impermanent.hpp"

#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <type_traits>

using impermanence::impermanent;
using impermanence::noise_config;
using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;
using namespace std::chrono_literals;

static_assert(
    !std::is_convertible_v<double, std::chrono::duration<double>>,
    "bare double must not implicitly convert to duration"
);

static TimePoint tp_sec(double seconds) {
    return TimePoint{} +
           std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));
}

static void check(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "FAILED: " << msg << '\n';
        std::exit(1);
    }
}

// 1. Drop-in variable API, validation, timestamp calls, and edge cases
static void test_api() {
    const TimePoint t0{};
    impermanent<double> x(5.0, {.sigma = 0.0}, t0);
    check(x(t0) == 5.0, "zero-noise initial value");
    check(x(t0 + 10s) == 5.0, "zero-noise constant");

    // Wall-clock arithmetic drop-in check (no noise => exact arithmetic)
    impermanent<double> y(3.0);
    double sum = y + 4.0;
    check(sum == 7.0, "implicit conversion in addition");
    y += 2.0;
    check(static_cast<double>(y) == 5.0, "compound +=");
    y -= 1.0;
    check(static_cast<double>(y) == 4.0, "compound -=");
    y *= 3.0;
    check(static_cast<double>(y) == 12.0, "compound *=");
    y /= 4.0;
    check(static_cast<double>(y) == 3.0, "compound /=");
    y = 1.0;
    check(std::abs(std::sin(y) - std::sin(1.0)) < 1e-12, "std::sin drop-in");

    // Requiring explicit timescale_min / timescale_max for 0 < alpha < 2
    bool missing_band_threw = false;
    try {
        impermanent<double> bad(0.0, {.sigma = 0.1, .alpha = 1.0});
    } catch (const std::invalid_argument&) {
        missing_band_threw = true;
    }
    check(missing_band_threw, "missing timescale_min/timescale_max throws for 1/f");

    // Exact initial value, reproducibility, idempotence, and backward-timestamp
    // guard
    const noise_config c_ref{
        .sigma = 0.5, .alpha = 1.0, .timescale_min = 100us, .timescale_max = 10000s, .seed = 77
    };
    impermanent<double> v1(7.5, c_ref, t0);
    impermanent<double> v2(7.5, c_ref, t0);
    check(std::abs(v1(t0) - 7.5) < 1e-12, "exact initial value");

    const double a1 = v1(t0 + 250ms);
    const double a2 = v2(t0 + 250ms);
    check(std::abs(a1 - a2) < 1e-12, "seeded reproducibility");
    check(v1(t0 + 250ms) == a1, "idempotent read at identical timestamp");

    bool threw = false;
    try {
        (void)v1(t0 + 100ms);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    check(threw, "backward timestamp throws");

    // float specialization
    impermanent<float> xf(
        2.0f,
        {.sigma = 0.1, .alpha = 1.0, .timescale_min = 1ms, .timescale_max = 1000s, .seed = 7},
        t0
    );
    check(std::abs(xf(t0) - 2.0f) < 1e-5f, "float specialization");
    (void)xf(t0 + 100ms);

    std::cout << "[PASS] Drop-in API, validation, timestamps, and edge cases\n";
}

// 2. Irregular-timestamp invariance: single jump vs. 25 random sub-steps must
// match identically
static void test_irregular_invariance() {
    constexpr int N = 40000;
    constexpr double T = 3.7;
    const TimePoint t0{};
    const TimePoint t_end = tp_sec(T);
    const noise_config cfg{
        .sigma = 0.7,
        .alpha = 1.0,
        .timescale_min = 1ms,
        .timescale_max = 1000s,
        .modes_per_decade = 2,
    };

    double var_direct = 0.0;
    double var_substep = 0.0;
    std::mt19937_64 step_rng(12345);
    std::uniform_real_distribution<double> udist(0.0, 1.0);

    for (int i = 0; i < N; ++i) {
        noise_config c1 = cfg;
        c1.seed = 100000ULL + static_cast<std::uint64_t>(i);
        impermanent<double> v_direct(0.0, c1, t0);
        const double d1 = v_direct(t_end);
        var_direct += d1 * d1;

        noise_config c2 = cfg;
        c2.seed = 200000ULL + static_cast<std::uint64_t>(i);
        impermanent<double> v_sub(0.0, c2, t0);
        double t = 0.0;
        for (int s = 0; s < 25; ++s) {
            t += (T - t) * (0.05 + 0.25 * udist(step_rng));
            (void)v_sub(tp_sec(t));
        }
        const double d2 = v_sub(t_end);
        var_substep += d2 * d2;
    }
    var_direct /= N;
    var_substep /= N;

    const double rel = std::abs(var_direct - var_substep) / var_direct;
    std::cout << "[PASS] Irregular-timestamp invariance (1/f, T=" << T
              << "): single-jump var=" << std::fixed << std::setprecision(4) << var_direct
              << ", 25-random-substep var=" << var_substep << " (rel diff " << std::setprecision(2)
              << 100.0 * rel << "%)\n";
    check(rel < 0.03, "irregular-timestamp variance mismatch");
}

// 3. Structure function <[x(t+dt) - x(t)]^2> across alphas (0, 1, 1.5, 2) with
// non-unit timescale0
static void test_structure_functions() {
    constexpr int N = 30000;
    constexpr double sigma = 0.5;
    constexpr std::chrono::duration<double> tau0 = 400ms;
    const TimePoint t0{};

    // (a) alpha = 2 (Brownian): exact 2 * pi * sigma^2 * (dt / tau0)
    {
        const double dt = 1.7;
        const TimePoint t1 = tp_sec(dt);
        double m2 = 0.0;
        for (int i = 0; i < N; ++i) {
            impermanent<double> x(
                10.0,
                noise_config{
                    .sigma = sigma,
                    .alpha = 2.0,
                    .timescale0 = tau0,
                    .seed = 300000ULL + static_cast<std::uint64_t>(i)
                },
                t0
            );
            const double d = x(t1) - 10.0;
            m2 += d * d;
        }
        m2 /= N;
        const double exact = 2.0 * std::numbers::pi * sigma * sigma * (dt / tau0.count());
        const double rel = std::abs(m2 - exact) / exact;
        std::cout << "[PASS] Brownian (alpha=2) structure fn: emp=" << std::setprecision(4) << m2
                  << ", exact=" << exact << " (err " << std::setprecision(2) << 100.0 * rel
                  << "%)\n";
        check(rel < 0.03, "Brownian variance mismatch");
    }

    // (b) alpha = 1.5: exact -4 * sigma^2 * Gamma(-0.5) * sin(3*pi/4) * sqrt(dt /
    // tau0)
    {
        const double dt = 0.5;
        const TimePoint t1 = tp_sec(dt);
        double m2 = 0.0;
        for (int i = 0; i < N; ++i) {
            impermanent<double> x(
                0.0,
                noise_config{
                    .sigma = sigma,
                    .alpha = 1.5,
                    .timescale0 = tau0,
                    .timescale_min = 100us,
                    .timescale_max = 10000s,
                    .modes_per_decade = 2,
                    .seed = 400000ULL + static_cast<std::uint64_t>(i)
                },
                t0
            );
            const double d = x(t1);
            m2 += d * d;
        }
        m2 /= N;
        const double exact = -4.0 * sigma * sigma * std::tgamma(-0.5) *
                             std::sin(0.75 * std::numbers::pi) * std::sqrt(dt / tau0.count());
        const double rel = std::abs(m2 - exact) / exact;
        std::cout << "[PASS] Fractional (alpha=1.5) structure fn: emp=" << std::setprecision(4)
                  << m2 << ", exact=" << exact << " (err " << std::setprecision(2) << 100.0 * rel
                  << "%)\n";
        check(rel < 0.03, "alpha=1.5 variance mismatch");
    }

    // (c) alpha = 1 (1/f pink): tau0 cancels; log slope = 4 * sigma^2 * ln(dt2 /
    // dt1)
    {
        const double dt1 = 0.01;
        const double dt2 = 1.0;
        const TimePoint t1 = tp_sec(dt1);
        const TimePoint t2 = tp_sec(dt2);
        double m2_1 = 0.0, m2_2 = 0.0;
        for (int i = 0; i < N; ++i) {
            impermanent<double> x1(
                0.0,
                noise_config{
                    .sigma = sigma,
                    .alpha = 1.0,
                    .timescale0 = tau0,
                    .timescale_min = 10us,
                    .timescale_max = 10000s,
                    .modes_per_decade = 2,
                    .seed = 500000ULL + static_cast<std::uint64_t>(i)
                },
                t0
            );
            const double d1 = x1(t1);
            m2_1 += d1 * d1;

            impermanent<double> x2(
                0.0,
                noise_config{
                    .sigma = sigma,
                    .alpha = 1.0,
                    .timescale0 = tau0,
                    .timescale_min = 10us,
                    .timescale_max = 10000s,
                    .modes_per_decade = 2,
                    .seed = 600000ULL + static_cast<std::uint64_t>(i)
                },
                t0
            );
            const double d2 = x2(t2);
            m2_2 += d2 * d2;
        }
        m2_1 /= N;
        m2_2 /= N;
        const double diff_emp = m2_2 - m2_1;
        const double diff_exact = 4.0 * sigma * sigma * std::log(dt2 / dt1);
        const double rel = std::abs(diff_emp - diff_exact) / diff_exact;
        std::cout << "[PASS] 1/f (alpha=1) log slope nu(1)-nu(0.01): emp=" << std::setprecision(4)
                  << diff_emp << ", exact=" << diff_exact << " (err " << std::setprecision(2)
                  << 100.0 * rel << "%)\n";
        check(rel < 0.04, "1/f logarithmic slope mismatch");
    }

    // (d) alpha = 0 (bandlimited white): exact 2 * pi * sigma^2 * (tau0 /
    // tau_min) * (1 - exp(-dt / tau_min))
    {
        constexpr std::chrono::duration<double> tau_min = 50ms;
        const double dt = 0.05;
        const TimePoint t1 = tp_sec(dt);
        double m2 = 0.0;
        for (int i = 0; i < N; ++i) {
            impermanent<double> x(
                0.0,
                noise_config{
                    .sigma = sigma,
                    .alpha = 0.0,
                    .timescale0 = tau0,
                    .timescale_min = tau_min,
                    .seed = 700000ULL + static_cast<std::uint64_t>(i)
                },
                t0
            );
            const double d = x(t1);
            m2 += d * d;
        }
        m2 /= N;
        const double exact = 2.0 * std::numbers::pi * sigma * sigma *
                             (tau0.count() / tau_min.count()) *
                             (-std::expm1(-dt / tau_min.count()));
        const double rel = std::abs(m2 - exact) / exact;
        std::cout << "[PASS] Bandlimited white (alpha=0) structure fn: emp=" << std::setprecision(4)
                  << m2 << ", exact=" << exact << " (err " << std::setprecision(2) << 100.0 * rel
                  << "%)\n";
        check(rel < 0.03, "alpha=0 variance mismatch");
    }
}

// 4. Microbenchmark: nanoseconds per x(tp) call for 8-decade 1/f noise
static void bench_throughput() {
    const TimePoint epoch{};
    impermanent<double> x(
        0.0,
        noise_config{
            .sigma = 1.0,
            .alpha = 1.0,
            .timescale_min = 100us,
            .timescale_max = 10000s,
            .modes_per_decade = 2,
            .seed = 999
        },
        epoch
    );
    constexpr int iters = 1'000'000;
    double sink = 0.0;
    const auto t0 = Clock::now();
    for (int i = 1; i <= iters; ++i) {
        sink += x(epoch + i * 1ms);
    }
    const auto t1 = Clock::now();
    const double ns = std::chrono::duration<double, std::nano>(t1 - t0).count() / iters;
    std::cout << "[BENCH] 8-decade 1/f: " << std::setprecision(1) << ns
              << " ns / x(tp)   (sink=" << std::setprecision(2) << sink << ")\n";
}

int main() {
    test_api();
    test_irregular_invariance();
    test_structure_functions();
    bench_throughput();
    return 0;
}
