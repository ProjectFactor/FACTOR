# Build FACTOR Core on Windows

Windows artifacts from this v32.1 integration tree are **not yet release
validated**. Production daemon, wallet tool, and GUI startup are guarded.

For a Linux build inside WSL, keep the source and build tree in the WSL
filesystem and follow the [Unix build guide](build-unix.md). A WSL binary
is a Linux binary; it does not qualify a native Windows release.

For a native Windows build, see the [MSVC status and requirements](build-windows-msvc.md).
The repository's `vcpkg.json` pins GMP 6.3.0 and Crypto++ 8.6.0, which
FACTOR requires even without wallet or GUI. The inherited Bitcoin Core
Windows recipes, executable names, data directories, and install prefixes
are not FACTOR instructions.

FACTOR's native Windows default data directory is
`%APPDATA%\Factorn`, as implemented by [GetDefaultDataDir()](../src/common/args.cpp).
Use [factorn.conf](bitcoin-conf.md) and the [release gates](release-process.md)
before considering an artifact deployable.
