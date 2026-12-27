// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Roman Schmied
//
// This program is free software: you can redistribute it and/or modify it under
// the terms of the GNU General Public License as published by the Free Software
// Foundation, either version 3 of the License, or (at your option) any later
// version.
//
// This program is distributed in the hope that it will be useful, but WITHOUT
// ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
// FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along with
// this program. If not, see <https://www.gnu.org/licenses/>.

#pragma once

#include <array>
#include <chrono>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <numbers>
#include <random>
#include <stdexcept>
#include <vector>

namespace impermanence {

namespace detail {

// Compact xoshiro256++ PRNG (Blackman & Vigna, public domain) to avoid the
// large per-variable state overhead of std::mt19937_64.
class xoshiro256pp {
  public:
    explicit xoshiro256pp(std::uint64_t seed) noexcept {
        for (auto& word : s_) {
            seed += 0x9e3779b97f4a7c15ULL;
            std::uint64_t z = seed;
            z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
            z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
            word = z ^ (z >> 31);
        }
    }

    std::uint64_t next_u64() noexcept {
        const std::uint64_t result = rotl(s_[0] + s_[3], 23) + s_[0];
        const std::uint64_t t = s_[1] << 17;
        s_[2] ^= s_[0];
        s_[3] ^= s_[1];
        s_[1] ^= s_[2];
        s_[0] ^= s_[3];
        s_[2] ^= t;
        s_[3] = rotl(s_[3], 45);
        return result;
    }

    // Uniform double in (0, 1] (strictly positive for safe log() in Box-Muller).
    double next_uniform_open0() noexcept {
        constexpr double scale = 0x1.0p-53;
        return static_cast<double>((next_u64() >> 11) + 1ULL) * scale;
    }

    // Standard normal N(0, 1) via Box-Muller with cached spare.
    double next_normal() noexcept {
        if (has_spare_) {
            has_spare_ = false;
            return spare_;
        }
        const double u1 = next_uniform_open0();
        const double u2 = next_uniform_open0();
        const double r = std::sqrt(-2.0 * std::log(u1));
        const double theta = 2.0 * std::numbers::pi * u2;
        spare_ = r * std::sin(theta);
        has_spare_ = true;
        return r * std::cos(theta);
    }

  private:
    static constexpr std::uint64_t rotl(std::uint64_t x, int k) noexcept {
        return (x << k) | (x >> (64 - k));
    }

    std::array<std::uint64_t, 4> s_{};
    double spare_ = 0.0;
    bool has_spare_ = false;
};

inline std::uint64_t default_seed() {
    std::random_device rd;
    return (static_cast<std::uint64_t>(rd()) << 32) ^ static_cast<std::uint64_t>(rd());
}

} // namespace detail

/// Configuration for a 1/f^alpha noise process with two-sided power spectrum
///   N(omega) = sigma^2 * tau0 * (|omega| * tau0)^(-alpha),
/// where tau0 = timescale0 [s], sigma has units of the variable, and
///   <n(t) n(t')> = integral_{-inf}^{inf} N(omega) exp(i * omega * (t - t'))
///   d(omega).
struct noise_config {
    double sigma = 0.0; ///< Noise amplitude in units of the variable.
    double alpha = 1.0; ///< Power-law exponent (white, pink, Brownian, or fractional).
    std::chrono::duration<double> timescale0{
        1.0
    }; ///< Characteristic timescale (cancels when alpha = 1).
    std::chrono::duration<double> timescale_min{
        0.0
    }; ///< Minimum timescale (required for 0 <= alpha < 2).
    std::chrono::duration<double> timescale_max{
        0.0
    }; ///< Maximum timescale (required for 0 < alpha < 2).
    int modes_per_decade = 2; ///< OU modes per frequency decade.
    std::uint64_t seed = 0;   ///< PRNG seed (zero draws from std::random_device).
};

/// A drop-in floating-point variable whose value drifts continuously according
/// to 1/f^alpha noise between reads, exact for arbitrary irregular timestamps.
///
/// Reads use `Clock::now()` automatically via implicit conversion (`double y =
/// x;`) or accept an explicit `Clock::time_point` via `x(tp)`.
///
/// Note: Reads advance the latent Markov state to the query timestamp
/// (statistically non-disturbing for a continuous-time process), so const reads
/// mutate internal state and are not thread-safe without external
/// synchronization.
template <std::floating_point T = double, class Clock = std::chrono::steady_clock>
class impermanent {
  public:
    using value_type = T;
    using clock_type = Clock;
    using time_point = typename Clock::time_point;

    /// Construct an impermanent variable pinned to `initial_value` at `t0`.
    explicit impermanent(
        T initial_value = T{0}, noise_config cfg = {}, time_point t0 = Clock::now()
    )
        : cfg_(cfg), t_prev_(t0), rng_(cfg.seed != 0 ? cfg.seed : detail::default_seed()) {
        validate_and_build(static_cast<double>(initial_value));
    }

    /// Implicit conversion: allows `double y = x;`, `x + 2.0`, `std::cout << x`.
    [[nodiscard]] operator T() const { return (*this)(Clock::now()); }

    /// Read at `tp` (defaults to `Clock::now()`); `tp` must be >= previous
    /// timestamp.
    [[nodiscard]] T operator()(time_point tp = Clock::now()) const {
        advance_to(tp);
        return static_cast<T>(current_value());
    }

    /// Reset the variable to `new_value` at `Clock::now()`, keeping the noise
    /// bath stationary.
    impermanent& operator=(T new_value) {
        advance_to(Clock::now());
        repin_value(static_cast<double>(new_value));
        return *this;
    }

    impermanent& operator+=(T delta) {
        advance_to(Clock::now());
        offset_ += static_cast<double>(delta);
        return *this;
    }

    impermanent& operator-=(T delta) {
        advance_to(Clock::now());
        offset_ -= static_cast<double>(delta);
        return *this;
    }

    impermanent& operator*=(T factor) {
        advance_to(Clock::now());
        repin_value(current_value() * static_cast<double>(factor));
        return *this;
    }

    impermanent& operator/=(T divisor) {
        advance_to(Clock::now());
        repin_value(current_value() / static_cast<double>(divisor));
        return *this;
    }

  private:
    struct ou_mode {
        double gamma; // relaxation rate [1/s]
        double weight;
        double z;
    };

    void validate_and_build(double x0) {
        if (cfg_.sigma < 0.0) {
            throw std::invalid_argument("impermanent: sigma must be non-negative");
        }
        if (cfg_.alpha < 0.0 || cfg_.alpha > 2.0) {
            throw std::invalid_argument("impermanent: alpha must lie in [0, 2]");
        }
        const double tau0 = cfg_.timescale0.count();
        if (tau0 <= 0.0) {
            throw std::invalid_argument("impermanent: timescale0 must be positive");
        }

        if (cfg_.sigma == 0.0 || cfg_.alpha == 2.0) {
            // Exact zero-noise or Brownian motion: no OU modes needed.
            offset_ = x0;
            return;
        }

        const double tau_min = cfg_.timescale_min.count();
        const double tau_max = cfg_.timescale_max.count();
        if (tau_min <= 0.0) {
            throw std::invalid_argument("impermanent: timescale_min must be positive");
        }
        if (cfg_.alpha > 0.0) {
            if (tau_max <= tau_min) {
                throw std::invalid_argument(
                    "impermanent: require 0 < timescale_min < timescale_max"
                );
            }
            if (cfg_.modes_per_decade < 1) {
                throw std::invalid_argument("impermanent: modes_per_decade must be >= 1");
            }
        }

        if (cfg_.alpha == 0.0) {
            // Bandlimited white noise: single Lorentzian mode with cutoff 1 /
            // timescale_min.
            const double gamma = 1.0 / tau_min;
            const double w = cfg_.sigma * std::sqrt(std::numbers::pi * (tau0 / tau_min));
            modes_.push_back({gamma, w, rng_.next_normal()});
        } else {
            // Markovian embedding padded beyond [1 / timescale_max, 1 /
            // timescale_min].
            const double r = std::pow(10.0, 1.0 / static_cast<double>(cfg_.modes_per_decade));
            const double g_start = 0.1 / tau_max;
            const double g_end = 10.0 / tau_min;
            const double pref = 2.0 * std::log(r) * std::sin(0.5 * std::numbers::pi * cfg_.alpha);

            for (double g = g_start; g <= g_end * (1.0 + 1e-9); g *= r) {
                const double w =
                    cfg_.sigma * std::sqrt(pref * std::pow(g * tau0, 1.0 - cfg_.alpha));
                modes_.push_back({g, w, rng_.next_normal()});
            }
        }

        offset_ = x0 - latent_sum();
    }

    void advance_to(time_point tp) const {
        const double dt = std::chrono::duration<double>(tp - t_prev_).count();
        if (dt < 0.0) {
            throw std::invalid_argument("impermanent: timestamps must be non-decreasing");
        }
        if (dt == 0.0) {
            return;
        }
        t_prev_ = tp;
        if (cfg_.sigma == 0.0) {
            return;
        }

        if (cfg_.alpha == 2.0) {
            offset_ += cfg_.sigma *
                       std::sqrt(2.0 * std::numbers::pi * (dt / cfg_.timescale0.count())) *
                       rng_.next_normal();
        } else {
            for (auto& m : modes_) {
                const double gdt = m.gamma * dt;
                const double decay = std::exp(-gdt);
                const double innov_std = std::sqrt(-std::expm1(-2.0 * gdt));
                m.z = decay * m.z + innov_std * rng_.next_normal();
            }
        }
    }

    double latent_sum() const noexcept {
        double s = 0.0;
        for (const auto& m : modes_) {
            s += m.weight * m.z;
        }
        return s;
    }

    double current_value() const noexcept { return offset_ + latent_sum(); }

    void repin_value(double new_val) noexcept { offset_ = new_val - latent_sum(); }

    noise_config cfg_;
    mutable time_point t_prev_;
    mutable double offset_ = 0.0;
    mutable std::vector<ou_mode> modes_;
    mutable detail::xoshiro256pp rng_;
};

} // namespace impermanence
