# Contributing

Thank you for considering contributing to this project!

## Quick Start

1. Fork the repository
2. Create a feature branch: `git checkout -b feature/my-feature`
3. Make your changes
4. Run the local checks below.
5. Build every firmware environment affected by the change. For shared engine
   changes, run all six `cli_esp32s2_*` / `cli_esp32s3_*` environments
6. Commit with a clear message: `git commit -m "feat: add X"`
7. Push and open a Pull Request

## Local checks

Run these commands from the repository root.

```bash
python scripts/generate_version.py check
python scripts/check_text_integrity.py
pio test -e native -e native_max
python scripts/test_neopixelbus.py
git diff --check
```

The NeoPixelBus check requires `g++` and runs with and without `NDEBUG`.
Use separate PlatformIO package directories for Arduino cores 2.x and 3.x
as described in the README. On Windows, run `.\scripts\pio.cmd` with the
same arguments. If the wrapper cannot find the VS Code-managed PlatformIO
Core, stop and check that installation. CI also builds the native ESP-IDF
component on ESP-IDF 5.3 and 6.0 for both supported chips.

## Guidelines

### Code Style

- Follow the existing C++ style in the surrounding file
- Use `constexpr` instead of macros for constants
- Prefer explicit over implicit
- No heap allocations in steady-state library code

### Commits

- Use [Conventional Commits](https://www.conventionalcommits.org/) format:
  - `feat:` new feature
  - `fix:` bug fix
  - `docs:` documentation only
  - `refactor:` code change that neither fixes a bug nor adds a feature
  - `test:` adding or updating tests
  - `chore:` maintenance tasks

### Pull Requests

- Keep PRs focused (one feature/fix per PR)
- Update documentation if needed
- Add changelog entry under `[Unreleased]`
- Ensure CI passes

### What We Accept

- Bug fixes
- Documentation improvements
- Performance improvements (with benchmarks)
- New examples (if they demonstrate a common use case)

### What We Probably Won't Accept

- Breaking API changes without discussion
- Heavy dependencies
- Platform-specific code in the library core
- Features that add heap allocations in steady state

## Questions?

Use [GitHub Issues](https://github.com/janhavelka/StatusLED/issues) for
questions. Follow [the security policy](SECURITY.md) for private vulnerability
reports.
