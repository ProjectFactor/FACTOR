# Install FACTOR Core

FACTOR Core v32.1.0 archives for Linux and Windows x86_64 include the node,
command-line tools, wallet tool, and GUI. The release also offers the node
(`factornd`) and GUI (`factorn-qt`) as separate downloads for each platform.
Check every downloaded file against the `SHA256SUMS` on the
[FACTOR release page](https://github.com/ProjectFactor/FACTOR/releases).
For a separate Linux executable, run `chmod +x` on the downloaded file before
launching it.

- [Linux installation and checks](doc/INSTALL_linux.md)
- [Windows build and installation status](doc/build-windows.md)
- [Source build and dependencies](doc/build-unix.md)

Back up your wallets and stop the old node cleanly before upgrading. Do not
delete its data directory during installation; confirm the new node starts
and synchronizes. See [wallet and data files](doc/files.md) and the
[FACTOR release notes](doc/release-notes.md). Bitcoin Core binaries are not
FACTOR binaries.
