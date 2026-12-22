# FACTOR Core Linux install status

This v32.1 integration tree is pre-release. Its production daemon, wallet
tool, and GUI refuse startup while historical FACTOR chain and wallet
compatibility are validated. Do not install its binaries as an operational
replacement for a released FACTOR node.

Linux builders must use the exact required GMP 6.3.0 and Crypto++ 8.6.0
versions and inspect runtime library linkage on the target distribution.
The GUI additionally depends on Qt and platform plugins. Source build
instructions are in [build-unix.md](build-unix.md); release requirements are
in [release-process.md](release-process.md).

Read the release notes and verified checksums of an approved
[FACTOR release](https://github.com/ProjectFactor/FACTOR/releases) before
installing it. Bitcoin Core binaries and support resources do not serve
the FACTOR chain.
