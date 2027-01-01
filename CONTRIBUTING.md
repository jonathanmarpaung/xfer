# Contributing to XFER

1. Fork the repository and clone with `git clone --recursive`.
2. Follow [docs/STYLE_GUIDE.md](docs/STYLE_GUIDE.md) and format with `clang-format`.
3. Use Conventional Commits (`feat(core):`, `fix(pal):`, `docs:`, `test:`, `build(cmake):`).
4. Ensure all tests pass under `linux-asan` and `linux-tsan` (or `win-release`).
5. Include benchmark numbers when modifying hot-path code.
