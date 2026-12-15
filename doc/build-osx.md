# Build FACTOR Core on macOS

macOS artifacts from this v32.1 integration tree are **not yet release
validated**. Production daemon, wallet tool, and GUI startup are guarded.
Use an isolated source build only for port development and testing.

Install Xcode command-line tools and CMake 3.22 or newer. FACTOR also requires
GMP 6.3.0 and Crypto++ 8.6.0 exactly, including without a wallet. The
[depends system](../depends/README.md) pins both versions. For a headless
build from the FACTOR repository root:

```sh
make -C depends NO_QT=1
factor_host="$(./depends/config.guess)"
cmake -S . -B build -DCMAKE_PREFIX_PATH="$PWD/depends/$factor_host" \
  -DBUILD_GUI=OFF -DENABLE_IPC=OFF
cmake --build build -j2
```

If dependencies are installed separately, provide CMake their exact
locations. For GUI development, install Qt 6.2+ and configure
`-DBUILD_GUI=ON`; its startup remains guarded. See
[dependencies](dependencies.md), the [functional test guide](../test/functional/README.md),
and the [release gates](release-process.md). Do not copy Bitcoin Core
`~/Library/Application Support/Bitcoin` instructions: FACTOR's default is
`~/Library/Application Support/Factorn`.

This guide has not been validated as a macOS release build. The Bitcoin Core
v32.1 macOS instructions are upstream engineering provenance only.
