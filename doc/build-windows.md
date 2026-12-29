# Build and install FACTOR Core on Windows

The portable Windows x86_64 v32.1.0 candidate is planned for cross-build and
validation. It targets the node, command-line tools, wallet tool, and GUI.
A native Windows run remains necessary before the package is release-ready;
the current candidate does not include an installer.

When an approved package is available, verify its checksum and any published
signature, back up wallets, and stop the existing FACTOR node before replacing
executables. Extract the archive into a new directory and check the executable
version and GUI startup on Windows. Keep the existing data directory until
the new node has started and caught up. See [wallet and data files](files.md)
and the [FACTOR release notes](release-notes.md).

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
Review [factorn.conf](bitcoin-conf.md) and native platform test results
before considering an artifact deployable.
