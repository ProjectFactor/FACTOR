# Contributing to FACTOR Core

FACTOR is an independent UTXO chain with factoring proof of work, its own
monetary rules, and Deadpool. This tree integrates Bitcoin Core v32.1
components with that chain. Production startup is guarded while the port is
validated; see the [status](README.md#status).

Use [FACTOR issues](https://github.com/ProjectFactor/FACTOR/issues) and
[pull requests](https://github.com/ProjectFactor/FACTOR/pulls) for this
repository, including its GUI. For vulnerabilities, follow
[SECURITY.md](SECURITY.md) and keep sensitive details private. Bitcoin Core
support channels and governance are not FACTOR project policy.

## Changes and review

Keep patches focused and explain the behavior being changed. For consensus
or network changes, document the old and new rules, affected networks and
deployment boundaries, arithmetic and serialization effects, historical
chain compatibility, and old/new node interaction. Preserve FACTOR's proof
of work, rewards, network identity, and Deadpool unless the change has
explicit FACTOR consensus approval.

Port inherited tests to FACTOR's existing mainnet, testnet, or regtest as
appropriate. Use FACTOR genesis, block headers, proof rules, addresses,
subsidies, and chain fixtures. Add meaningful regression coverage for changed
behavior, and report which builds and tests actually ran. Passing a regtest
case alone does not establish mainnet compatibility.

The [FACTOR source documentation](https://github.com/ProjectFactor/FACTOR/blob/main/doc/README.md)
and [official website](https://projectfactor.io/) describe the established
chain. The [local documentation index](doc/README.md) identifies port-specific
notes and inherited Bitcoin engineering references. Update relevant FACTOR
documentation when behavior changes. Treat papers, announcements, proposals,
and observed chain data according to their actual status.

## Checks and provenance

After a configured CMake build, use `ctest --test-dir build --output-on-failure`
and `build/test/functional/test_runner.py` for relevant test cases. Validation
binaries and functional tests require isolated disposable data under
`FACTOR_VALIDATION_ROOT`; never point them at a live node's data. For
documentation-only changes, review sources and links and run
`git diff --check`.

FACTOR descends from Bitcoin Core v22.0, and this port imports Bitcoin Core
v32.1 engineering. Preserve upstream copyright notices, MIT licensing, and
third-party attribution; see [COPYING](COPYING). The
[Bitcoin Core contribution guide](https://github.com/bitcoin/bitcoin/blob/v32.1/CONTRIBUTING.md)
is upstream provenance and an engineering reference, not FACTOR governance.
