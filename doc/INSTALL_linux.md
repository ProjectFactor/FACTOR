# Install FACTOR Core on Linux

The portable Linux x86_64 v32.1.0 candidate is planned; validation is pending.
Before using an approved package, compare its checksum with the
[FACTOR release](https://github.com/ProjectFactor/FACTOR/releases) and verify
any published signature. Back up wallets and stop a running FACTOR
node fully before replacing executables. Extract the package into a new
directory, check the executable version, and retain the previous data
directory until the new node has caught up. See [wallet and data files](files.md).

The candidate targets `factornd`, `factorn-cli`, the other command-line tools,
the wallet tool, and `factorn-qt`. Builders must use the exact required GMP
6.3.0 and Crypto++ 8.6.0 versions, and check runtime library linkage. The GUI
also needs Qt and its platform plugins. Source build instructions are in the
[Unix build guide](build-unix.md).

Read the [FACTOR release notes](release-notes.md) for the claim RPC change and
the staged soft fork. Bitcoin Core binaries do not serve the FACTOR chain.
