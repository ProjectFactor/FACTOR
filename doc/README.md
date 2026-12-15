# FACTOR Core documentation

This tree integrates Bitcoin Core v32.1 infrastructure with FACTOR's
factoring proof of work, network identity, monetary rules, and Deadpool
protocol. It is a pre-release port. The [root README](../README.md) describes
the current startup guards; do not use validation binaries on live node data.

## FACTOR references

- [Current FACTOR source documentation](https://github.com/ProjectFactor/FACTOR/blob/main/doc/README.md) covers existing chain behavior and links the versioned consensus, difficulty, monetary, Deadpool, mining, and RPC references.
- [Official FACTOR website](https://projectfactor.io/) provides public project knowledge.
- [GUI payment URI notes](factor-gui-payment-uris.md) describe the integration behavior under test.
- [Functional test guide](../test/functional/README.md), [contribution guide](../CONTRIBUTING.md), and [security guidance](../SECURITY.md) apply to this tree.

## Build, data, and release guides

- [Dependencies](dependencies.md) and [Unix build](build-unix.md)
- [macOS build status](build-osx.md) and [Windows build status](build-windows.md)
- [FreeBSD](build-freebsd.md), [OpenBSD](build-openbsd.md), and [NetBSD](build-netbsd.md) build status
- [Configuration](bitcoin-conf.md) and [data paths](files.md)
- [Release gates](release-process.md) and [FACTOR manpages](man/README.md)
- [v32.1 validation audit](factor-v32-release-audit.md) records completed checks and remaining release decisions.

## Inherited engineering manuals

The [developer notes](developer-notes.md), [RPC interface](JSON-RPC-interface.md),
and [fuzzing guide](fuzzing.md) retain upstream Bitcoin Core v32.1 material.
Use them as engineering references and check each instruction against this
tree. Their Bitcoin network values, executable names, and support links are
not FACTOR instructions. FACTOR's versioned source, deployment rules, and
validated chain data govern this port.

FACTOR and Bitcoin Core source attribution and the MIT license are preserved
in [COPYING](../COPYING).
