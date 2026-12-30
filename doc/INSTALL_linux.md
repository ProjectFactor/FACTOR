# Install FACTOR Core on Linux

The Linux x86_64 v32.1.0 package targets Ubuntu 24.04 and 26.04. It includes
`factornd`, `factorn-cli`, `factorn-tx`, `factorn-util`, `factorn-wallet`, and
`factorn-qt`.

Before installing a published package, compare its checksum with the
[FACTOR release](https://github.com/ProjectFactor/FACTOR/releases) and verify
any published signature. Back up wallets and stop the running FACTOR node
before replacing executables. Extract the archive into a new directory, check
the executable version, and keep the existing data directory until the new node
has started and caught up. See [wallet and data files](files.md).

For a source build, use GMP 6.3.0 and Crypto++ 8.6.0; building the GUI also
requires Qt. See the [Unix build guide](build-unix.md).

Read the [FACTOR release notes](release-notes.md) for the claim RPC change and
the staged soft fork. Bitcoin Core binaries do not serve the FACTOR chain.
