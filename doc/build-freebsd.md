# Build FACTOR Core on FreeBSD

This v32.1 integration tree has **no validated FreeBSD release build**.
This platform has no validated release artifact. Inspect the intended build
and its dependencies before deployment.

FACTOR requires CMake 3.22 or newer, GMP 6.3.0 and Crypto++ 8.6.0 exactly,
including for headless or wallet-disabled builds. Install those versions
through a compatible package source or the repository's
[depends system](../depends/README.md), then configure from the FACTOR
repository root:

```sh
cmake -S . -B build -DBUILD_GUI=OFF -DENABLE_IPC=OFF
cmake --build build
```

Supply `CMAKE_PREFIX_PATH` or the relevant CMake dependency paths if
the pinned libraries are outside standard locations. See
[dependencies](dependencies.md) and the [Unix guide](build-unix.md). Record compiler, libraries, build
options, and test results before making a FreeBSD support claim.

The inherited Bitcoin Core FreeBSD guide was an upstream reference; its
Bitcoin repository URL, executable names, and platform support statements
do not apply to FACTOR.
