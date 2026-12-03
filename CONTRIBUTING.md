# Contributing to FACTOR Core

Contributions in consensus engineering, computational mathematics, number theory, cryptography, CPU/GPU optimization, node/wallet integration, tests and documentation are welcome. Start with the [architecture](doc/factor-architecture.md), [documentation index](doc/README.md), [build instructions](INSTALL.md) and [agent guidance](AGENTS.md).

Use [ProjectFactor/FACTOR issues](https://github.com/ProjectFactor/FACTOR/issues) and [pull requests](https://github.com/ProjectFactor/FACTOR/pulls), including for changes to the GUI in this checkout. Related miner, IFaaS utility and lightweight-wallet repositories have their own trackers. Do not send FACTOR users to Bitcoin Core support or GUI trackers. For exploitable vulnerabilities, follow [SECURITY.md](SECURITY.md) and keep sensitive details private.

## Changes and review

Discuss substantial behavior or protocol proposals through the FACTOR tracker with reproducible motivation. Keep patches focused, preserve local work, explain the problem and resulting behavior, and follow the applicable [developer notes](doc/developer-notes.md). Preserve useful upstream style, locking, review and test practices; Bitcoin Core's governance, mailing-list approvals, mandatory BIP process and release-manager roles are not established FACTOR policy.

For consensus changes, identify every affected validation path, network, deployment and historical boundary. Explain old/new node compatibility and obtain careful mathematical and implementation review. Include meaningful unit and functional regression coverage for behavior changes. Distinguish code inclusion, release and activation; a successful test chain does not prove live mainnet state.

Update the corresponding `doc/factor-*.md` references when behavior changes, refresh [llms.txt](llms.txt) when navigation changes, and provide a small handoff for affected [website knowledge](https://projectfactor.io/knowledge) modules. Do not silently publish changes to the website or other repositories.

For mathematical/optimization work, state assumptions and separate proofs, heuristics, preliminary reports and measured results. Provide controlled inputs, exact revisions, hardware, parameters and complete timing boundaries; see [benchmark guidance](doc/factor-benchmarks.md).

## Existing checks

After an appropriately configured build:

```sh
make check
src/test/test_factorn --run_test=asert_tests,pow_tests,deadpool_tests
python3 test/functional/test_runner.py feature_deadpool.py rpc_deadpool.py feature_interim_daa.py mining_future_tip.py
```

These target names and files exist in this checkout. Functional tests require working daemon/CLI binaries and test dependencies; Deadpool tests import `sympy`. Follow [functional test instructions](test/functional/README.md) and [fuzzing notes](doc/fuzzing.md) for wider changes. Documentation-only edits normally need link/source review and `git diff --check`, not a new test framework. Report exactly what ran and what failed or was unavailable.

Anyone can review. State the reviewed commit and whether review was conceptual, source-only or included tests. Explain objections and test evidence. Use atomic commits and descriptive messages when committing is authorized; avoid mixing behavior changes with unrelated formatting. Rebases and force pushes require care around shared work. AI agents must not push commits, branches or tags to any remote without the user's explicit permission for that push.

## Releases and licensing

See the [release process](doc/release-process.md) for preparation guidance. Release publication, support promises, remote settings and deployment require maintainer decisions; this document grants none of those permissions.

By contributing, license your original work under the [MIT license](COPYING), unless an existing file's license or `contrib/debian/copyright` specifies otherwise. Retain original author/source/license notices for third-party contributions. FACTOR descends from Bitcoin Core v22.0; useful engineering practices here derive from that upstream project, whose [historical contribution guide](https://github.com/bitcoin/bitcoin/blob/v22.0/CONTRIBUTING.md) remains an attribution/reference, not FACTOR governance.
