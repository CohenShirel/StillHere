# .github/workflows

`ci.yml` runs on GitHub for every pull request to `main`, and for every push to `main`.
A pull request is merged only when all four jobs are green.

| Job | What it runs | What it catches |
|---|---|---|
| format + cppcheck | `make format-check`, `make cppcheck` | code that is not formatted, and what static analysis finds |
| build + unit tests | `make host`, `make test` | compiler warnings (`-Werror`) and failing tests |
| ASan/UBSan + TSan | `make asan`, `make tsan` | memory errors, undefined behaviour and data races between the threads |
| cross-build for the Pi | `make pi` with Ubuntu's aarch64 compiler and a libgpiod v1 built by `tools/ci/build-libgpiod-arm64.sh` (not the Buildroot toolchain) | code that builds on the PC but not for the Pi |

clang-format is pinned to the version on the development machine, so the two never disagree.
cppcheck is not pinned: GitHub has 2.13 and the development machine 2.18.
