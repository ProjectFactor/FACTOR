# Build FACTOR Core on Unix

This guide describes a source build of the **pre-release v32.1 integration
tree**. The production daemon, wallet tool, and GUI currently refuse startup.
Use the [root status note](../README.md#status) and do not use validation
binaries on live node data.

## Prerequisites

Install a C++ toolchain, CMake 3.22 or newer, Python 3.10 or newer for tests,
and the dependencies listed in [dependencies.md](dependencies.md). FACTOR
requires **GMP 6.3.0** and **Crypto++ 8.6.0** even for headless or
wallet-disabled builds. CMake checks those exact versions.

The repository's [depends system](../depends/README.md) supplies the pinned
versions. For a native headless build, from the repository root:

```sh
make -C depends NO_QT=1
factor_host="$(./depends/config.guess)"
cmake -S . -B build -DCMAKE_PREFIX_PATH="$PWD/depends/$factor_host" \
  -DBUILD_GUI=OFF -DENABLE_IPC=OFF
cmake --build build -j2
```

Use the host prefix actually produced by depends. If dependencies are
installed separately, configure CMake with paths to those exact versions.
`-DENABLE_WALLET=OFF` disables the wallet and SQLite dependency; it does
not remove GMP or Crypto++ requirements. Enable the GUI with
`-DBUILD_GUI=ON` only after installing Qt 6.2+ and its required plugins.

## Verification

```sh
ctest --test-dir build --output-on-failure
python3 build/test/functional/test_runner.py
```

Some functional cases require additional Python modules and isolated
`FACTOR_VALIDATION_ROOT` data. Follow the [functional test guide](../test/functional/README.md)
and report the exact cases run. Build success alone does not establish
historical FACTOR chain compatibility or release readiness.

The inherited Bitcoin Core Unix guide supplied the CMake layout. FACTOR's
source and [release gates](release-process.md) govern this port.
