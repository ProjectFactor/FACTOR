# Build and install FACTOR Core on Windows

The Windows x86_64 v32.1.0 archive is cross-built and includes `factornd`,
`factorn-cli`, `factorn-tx`, `factorn-util`, `factorn-wallet`, and `factorn-qt`.
The release also offers `factornd.exe` and `factorn-qt.exe` as separate
downloads. It does not include an installer. The packages passed checksum,
binary security, and dependency checks; native Windows execution has not been
verified for this release.

Before installing any published download, compare its checksum with the
[FACTOR release](https://github.com/ProjectFactor/FACTOR/releases) and verify
any published signature. Back up wallets and stop the running FACTOR node
before replacing executables. Extract the archive into a new directory, or
save a separate executable where you want to run it. Check the executable
version and GUI startup, and keep the existing data directory until the new
node has started and caught up. See [wallet and data files](files.md)
and the [FACTOR release notes](release-notes.md).

For a Linux build inside WSL, keep the source and build tree in the WSL
filesystem and follow the [Unix build guide](build-unix.md). A WSL binary
is a Linux binary; it does not qualify a native Windows release.

For a native Windows build, see the [MSVC status and requirements](build-windows-msvc.md).
FACTOR requires GMP 6.3.0 and Crypto++ 8.6.0 even without the wallet or GUI.

FACTOR's default Windows data directory is `%APPDATA%\Factorn`.
For settings, see [factorn.conf](bitcoin-conf.md).
