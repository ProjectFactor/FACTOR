# Changelog

The Bitcoin Core v32.1 integration is a guarded pre-release branch. Its
[integration audit](doc/factor-v32-release-audit.md) records port changes and
validation; the entries below are the historical FACTOR v22-derived record.

Material FACTOR milestones, reviewed December 2, 2026. Publication dates below are GitHub release timestamps in UTC, not consensus activation dates. The latest published release returned by GitHub was v6.0.43. See [full provenance](doc/factor-history.md), [release index](doc/release-notes.md) and [official history](https://projectfactor.io/knowledge/history.md).

## Unreleased source after v6.0.43

- `498804af7` (2026-04-21): regtest future-tip startup/mining fix and regression test.
- `a1277dcd0` (2026-05-04), merged at `e224c5277` (2026-05-11): expose ASERT deployment in `getblockchaininfo`.
- Documentation modernization (unreleased): FACTOR technical references, corrected operational entry points, disclosure guidance, repository knowledge index and website handoff. No release or consensus activation is implied.

## Published releases

| Published date | Release | Material change |
| --- | --- | --- |
| 2026-04-16 | [v6.0.43](https://github.com/ProjectFactor/FACTOR/releases/tag/v6.0.43) | FACTOR-specific ASERT-inspired difficulty adjustment and stability work. |
| 2026-03-26 | [v5.3.420](https://github.com/ProjectFactor/FACTOR/releases/tag/v5.3.420) | Improved block header validation. |
| 2026-02-04 | [v5.3.69](https://github.com/ProjectFactor/FACTOR/releases/tag/v5.3.69) | Interim 42-block difficulty adjustment path and deployment configuration. |
| 2025-09-24 | [v5.2.69](https://github.com/ProjectFactor/FACTOR/releases/tag/v5.2.69) | Bug fixes and README changes; binary rename was announced as future intent, not accomplished here. |
| 2025-07-13 | [v5.1.42](https://github.com/ProjectFactor/FACTOR/releases/tag/v5.1.42) | Hard-difficulty removal; confidential/homomorphic IFaaS settlement discussed as research. |
| 2025-02-02 | [v5.0.70](https://github.com/ProjectFactor/FACTOR/releases/tag/v5.0.70) | `getblocktemplate` bug fix. |
| 2025-01-07 | [v5.0.69](https://github.com/ProjectFactor/FACTOR/releases/tag/v5.0.69) | Deadpool/IFaaS implementation, new RPCs and applicable upstream vulnerability patches. |
| 2022-06-08 | [v4.23.69](https://github.com/ProjectFactor/FACTOR/releases/tag/v4.23.69) | Early FACT0RN maintenance release; consult its original release notes. |
| 2022-05-24 | [v4.22.69](https://github.com/ProjectFactor/FACTOR/releases/tag/v4.22.69) | Early FACT0RN maintenance release; consult its original release notes. |
| 2022-04-21 | [v4.21.69](https://github.com/ProjectFactor/FACTOR/releases/tag/v4.21.69) | Early chain restart, explicitly documented in the release title. |
| 2022-04-20 | [v4.20.69](https://github.com/ProjectFactor/FACTOR/releases/tag/v4.20.69) | Original FACT0RN launch release. |

## Publications and identity

- 2025-10-02: [official rebrand publication](https://projectfactor.io/blog/unlocking-the-future-of-compute-welcome-to-factor), with public founder and design credits.
- 2022-05-27: [Coinbase technical publication](https://www.coinbase.com/blog/fact0rn-blockchain-integer-factorization-as-proof-of-work-pow), documenting the design, April 20 launch and historical development funding.

Versioned source and validated chain state determine actual protocol behavior. Bitcoin Core release history retained in `doc/release-notes/` and the upstream archive in `doc/release-notes.md` is lineage evidence, not FACTOR's release schedule.
