# FACTOR Core build dependencies

This v32.1 integration tree uses CMake 3.22 or newer. Its production binaries
are guarded while runtime and historical-chain validation continue.

| Dependency | Requirement in this tree |
| --- | --- |
| GMP and GMP C++ | **6.3.0 exactly**, required for all node builds |
| Crypto++ | **8.6.0 exactly**, required for all node builds |
| CMake | 3.22 or newer |
| C++ toolchain | Must satisfy this tree's CMake feature checks |
| SQLite | 3.7.17 or newer when wallet support is enabled |
| Qt | 6.2 or newer when the GUI is enabled |
| Python | 3.10 or newer for scripts and tests |
| Boost | 1.74 or newer where required by enabled targets and tests |

GMP and Crypto++ are FACTOR consensus dependencies, including headless
and wallet-disabled builds. The [depends system](../depends/README.md)
provides the exact required versions; use its actual produced host prefix
when configuring CMake. See the [Unix](build-unix.md), [macOS](build-osx.md),
and [Windows](build-windows.md) build notes for platform status.

Optional features may require Cap'n Proto/libmultiprocess (IPC), ZeroMQ,
QRencode, and platform-specific GUI or tracing libraries. Inspect the
selected CMake options and exact target before adding those dependencies.
The inherited Bitcoin Core dependency list is upstream engineering
provenance, not a FACTOR platform support statement.
