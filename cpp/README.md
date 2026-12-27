# `impermanent.hpp` (C++20)

A zero-dependency, single-header C++20 implementation of **impermanent variables**: floating-point variables whose values drift continuously between reads according to $1/f^\alpha$ noise ($0 \le \alpha \le 2$), exact for arbitrary irregular timestamps.

Part of the [Impermanence](../README.md) repository (see the root README for the conceptual and philosophical background).

## Quick start

Copy [`impermanent.hpp`](impermanent.hpp) into your project and compile with `-std=c++20`. See [`example.cpp`](example.cpp) for a runnable demonstration of wall-clock reads, resets, explicit `Clock::time_point` timestamps, and shared-timestamp reads across multiple variables.

## Noise model & convention

The noise $n(t)$ has two-sided power spectrum

$$N(\omega) = \sigma^2 \tau_0\left(\lvert\omega\rvert \tau_0\right)^{-\alpha}, \qquad \langle n(t)\,n(t')\rangle = \int_{-\infty}^{\infty} N(\omega)\,e^{\mathrm{i}\omega(t-t')}\,\mathrm{d}\omega,$$

where $\tau_0 = \text{\texttt{timescale0}}$, `timescale_min`, and `timescale_max` are standard-library `std::chrono::duration<double>` values (e.g. `100us`, `1s`, `3h` via `std::chrono_literals`), $\sigma$ has the same units as the variable itself, and $0 \le \alpha \le 2$:

- **Brownian noise ($\alpha = 2$):** Short-circuits to an exact 1-scalar Wiener process with increment variance $\langle [n(t+\Delta t)-n(t)]^2\rangle = 2\pi \sigma^2 (\Delta t / \tau_0)$. Neither `timescale_min` nor `timescale_max` is required.
- **$1/f^\alpha$ noise ($0 < \alpha < 2$):** Exact irregular-$\Delta t$ Markovian embedding using log-spaced Ornstein–Uhlenbeck modes spanning $[\tau_{\max}^{-1}, \tau_{\min}^{-1}]$ (padded by one decade at each end) with weights $w_k = \sigma\sqrt{2\ln(r)\sin(\pi\alpha/2)}\,(\gamma_k\tau_0)^{(1-\alpha)/2}$ and `std::expm1`-safe transitions. Both `timescale_min` and `timescale_max` must be specified explicitly. For $1/f$ pink noise ($\alpha = 1$), $\tau_0$ cancels identically by scale invariance.
- **Bandlimited white noise ($\alpha = 0$):** Single Ornstein–Uhlenbeck mode with correlation time `timescale_min` (must be specified) and stationary variance $\pi\sigma^2(\tau_0/\tau_{\min})$.

At construction (or reassignment), the variable is pinned via shifted free noise $x(t) = x_0 + n(t) - n(t_0)$: no external equilibrium is assumed, the ensemble mean stays $x_0$, and increments have exact structure function $\langle [x(t) - x(t_0)]^2\rangle = 2[C(0) - C(t - t_0)]$.

## API

`impermanent<T, Clock>` exposes only drop-in value operations—its internal state is hidden from the caller:

| Operation | Behavior |
| :--- | :--- |
| `impermanent<double> x(x0, cfg)` | Pin to `x0` at `Clock::now()` |
| `impermanent<double> x(x0, cfg, t0)` | Pin to `x0` at explicit `Clock::time_point` `t0` |
| `double v = x;` / `x()` | Read at `Clock::now()` |
| `x(tp)` | Read at explicit `Clock::time_point` `tp` |
| `x = v;`, `x += d;`, `x -= d;`, `x *= f;`, `x /= d;` | Update at `Clock::now()` |

Timestamps must be non-decreasing (`tp >= t_prev`); reads at an identical timestamp are idempotent. Reads advance internal latent state (`mutable`) and are not thread-safe without external locking.

## Building & testing

No CMake required—just use the included [`Makefile`](Makefile):

```sh
make test         # build and run unit + statistical tests and benchmark
make run-example  # build and run the usage example
make clean
```
