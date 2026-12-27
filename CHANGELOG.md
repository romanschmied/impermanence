# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [0.7.0] - 2026-12-27

### Added
- Zero-dependency, single-header C++20 implementation in `cpp/impermanent.hpp` generalizing impermanent variables to power-law noise spectra $N(\omega) = \sigma^2 \tau_0 (|\omega|\tau_0)^{-\alpha}$ for $0 \le \alpha \le 2$:
  - Exact single-scalar Wiener process at $\alpha = 2$ (matching the Mathematica package).
  - Exact irregular-timestamp Ornstein–Uhlenbeck Markovian embedding for $0 < \alpha < 2$ and bandlimited white noise at $\alpha = 0$, configured with standard-library `std::chrono::duration<double>` timescales (`timescale0`, `timescale_min`, `timescale_max`).
  - Minimal drop-in floating-point interface (`operator T()`, `operator()(time_point)`, `=`, `+=`, `-=`, `*=`, `/=`) with internal state hidden from callers.
- Runnable usage example (`cpp/example.cpp`), unit and statistical verification suite (`cpp/test_impermanent.cpp`), `cpp/Makefile`, `cpp/README.md`, and `cpp/.clangd`.
- `GPL-3.0-or-later` SPDX and copyright headers on all C++ source files.
- Root `CHANGELOG.md`.

### Changed
- Restructured the repository into separate top-level `mathematica/` and `cpp/` directories (Mathematica package remains at v0.6.1).
- Updated root `README.md` and `.gitignore` to cover both Mathematica and C++20.

## [0.6.1] - 2018-03-23

### Changed
- Minor Mathematica documentation fix.

## [0.6.0] - 2018-02-06

### Added
- Mathematica tutorial (`Impermanence.nb`).
- Initialization facility in `MakeImpermanentVariable` (defaulting to `0`).

### Changed
- Edited Mathematica documentation.

## [0.5.0] - 2018-01-31

### Added
- `ImpermanentVariableGet`, `ImpermanentVariableSet`, and `ImpermanentVariableSetArray`.
- `ReadProtected` attribute on every impermanent variable.
- Blocked delayed assignments (`SetDelayed`) and mapped `TagSet` / `TagSetDelayed` to `Set` / `SetDelayed`.
- Protected impermanent-variable symbols from accidental modification outside `Set`.

### Changed
- Used `HoldForm[x]` instead of `ToString[Unevaluated[x]]` in `Set` error messages, and `ClearAll[x]` instead of `Clear[x]` before redefining `x`.
- Updated Mathematica documentation (`Scope` of `Set` and `SetDelayed`).

## [0.4.0] - 2018-01-24

### Added
- Complex impermanent variables (numbers and tensors).
- `Locked`, `Protected`, and `ReadProtected` attributes on `MakeImpermanentVariable`.
- Comments on `MachinePrecision` limitations and Zeno effect.

### Changed
- Changed `ImpermanenceVersion` attribute from `ReadProtected` to `Protected`.

## [0.3.0] - 2018-01-15

### Added
- Documentation in Wolfram Application format.

### Changed
- Renamed package from `DiffusingVariables` to `Impermanence`.

## [0.2.0] - 2018-01-10

### Added
- Support for numbers, tensors, and strings, with error messaging on assignment to unsupported types.

## [0.1.0] - 2018-01-08

### Added
- First packaged Mathematica version (`DiffusingVariables`).

[0.7.0]: https://github.com/romanschmied/impermanence/compare/v0.6.1...v0.7.0
[0.6.1]: https://github.com/romanschmied/impermanence/releases/tag/v0.6.1
