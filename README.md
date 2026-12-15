# FACTOR Core v32.1 integration tree

FACTOR is an independent UTXO Layer-1 with factoring proof of work, Deadpool
factorization bounties, and the FACT coin. It descends from Bitcoin Core v22.0.
This tree is integrating Bitcoin Core v32.1 components while preserving
FACTOR's own consensus, network identity, monetary rules, and Deadpool.

## Status

This is a **pre-release compatibility port**. Production daemon, wallet, and
GUI startup remain guarded while chain behavior and historical data are
validated. Validation binaries require `FACTOR_VALIDATION_ROOT` and isolated,
disposable data directories. Do not use them on a live node's data directory.
Building a target or passing an individual test does not make this tree a
released FACTOR node.

For released software, use the [FACTOR releases] and read the release notes
for the version you choose. The [official website] is the public project
resource. The source and applicable chain state establish consensus behavior.

## Work on the port

- [Documentation index](doc/README.md)
- [Functional test guide](test/functional/README.md) and [unit test guide](src/test/README.md)
- [Contributing](CONTRIBUTING.md) and [security reporting](SECURITY.md)
- [Established FACTOR chain documentation](https://github.com/ProjectFactor/FACTOR/blob/main/doc/README.md) for the existing rules

Bitcoin Core's engineering and MIT-licensed code remain credited in the
source and [license](COPYING). Its inherited manuals are useful references,
but Bitcoin network parameters, rewards, downloads, support channels, and
release process do not describe FACTOR.

[FACTOR releases]: https://github.com/ProjectFactor/FACTOR/releases
[official website]: https://projectfactor.io/
