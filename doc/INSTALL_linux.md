# FACTOR Core Linux install status

Production use of the v32.1 source was approved. Published artifacts and
final platform checks remain pending; inspect
the intended build before installing it.

Linux builders must use the exact required GMP 6.3.0 and Crypto++ 8.6.0
versions and inspect runtime library linkage on the target distribution.
The GUI additionally depends on Qt and platform plugins. Source build
instructions are in [build-unix.md](build-unix.md).

Read the release notes and verified checksums of an approved
[FACTOR release](https://github.com/ProjectFactor/FACTOR/releases) before
installing it. Bitcoin Core binaries and support resources do not serve
the FACTOR chain.
