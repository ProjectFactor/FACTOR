# History, releases and provenance

FACTOR evolved from the FACT0RN launch and a Bitcoin Core v22.0 codebase into a distinct factoring network with Deadpool and successive difficulty algorithms.

Reviewed source: [`e224c5277`](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/chainparams.cpp), version fields 6.0.43; documentation review December 2, 2026. This is a descriptive engineering reference. The applicable implementation and validated chain state determine active behavior; release publication alone does not prove activation.

## Dated milestones

| Date (UTC where release timestamp applies) | Event and evidence |
| --- | --- |
| 2022-04-20 | Original launch; [v4.20.69](https://github.com/ProjectFactor/FACTOR/releases/tag/v4.20.69) published 10:01 UTC. The [Coinbase report](https://www.coinbase.com/blog/fact0rn-blockchain-integer-factorization-as-proof-of-work-pow) also identifies this launch date. |
| 2022-04-21 | [v4.21.69](https://github.com/ProjectFactor/FACTOR/releases/tag/v4.21.69), published 21:06 UTC, explicitly titled as a chain restart after lessons from initial operation. The original launch date does not imply uninterrupted initial chain history. |
| 2022-05-27 | Original technical publication by Escanor Liones, associated in its public author information with GitHub handle ReverseControl. |
| 2025-01-07 | [v5.0.69](https://github.com/ProjectFactor/FACTOR/releases/tag/v5.0.69): Deadpool/IFaaS, related RPCs and applicable upstream vulnerability patches. Its startup speed claim is a release-author report, not independently measured here. |
| 2025-02-02 | [v5.0.70](https://github.com/ProjectFactor/FACTOR/releases/tag/v5.0.70): `getblocktemplate` bug fix. |
| 2025-07-13 | [v5.1.42](https://github.com/ProjectFactor/FACTOR/releases/tag/v5.1.42): hard-difficulty removal changes; confidential settlement discussed as research. |
| 2025-09-24 | [v5.2.69](https://github.com/ProjectFactor/FACTOR/releases/tag/v5.2.69): fixes and documentation updates. The announcement's intended future binary rename is not evidence that later binaries were renamed. |
| 2025-10-02 | [Official rebrand publication](https://projectfactor.io/blog/unlocking-the-future-of-compute-welcome-to-factor), publicly crediting Juan Luis Vargas Molina as Factor Founder and Rhubarb Media for branding/design. |
| 2026-02-04 | [v5.3.69](https://github.com/ProjectFactor/FACTOR/releases/tag/v5.3.69): interim 42-block DAA. |
| 2026-03-26 | [v5.3.420](https://github.com/ProjectFactor/FACTOR/releases/tag/v5.3.420): improved header validation. |
| 2026-04-16 | [v6.0.43](https://github.com/ProjectFactor/FACTOR/releases/tag/v6.0.43): FACTOR-specific ASERT-inspired DAA and stability work. Latest published release returned by GitHub on the review date. |
| After v6.0.43 | [498804af7](https://github.com/ProjectFactor/FACTOR/commit/498804af7): regtest future-tip startup/mining regression fix (2026-04-21). [a1277dcd0](https://github.com/ProjectFactor/FACTOR/commit/a1277dcd0), merged at reviewed HEAD on 2026-05-11: ASERT deployment reporting in `getblockchaininfo`. These are source changes beyond the published release. |

Dates above come from GitHub release publication metadata and local commit history, with project-publication dates identified separately. A tag, release, merge and activation are different events. See [difficulty deployment](factor-difficulty.md) and the concise [changelog](../CHANGELOG.md).

## Attribution and limits

Coinbase Crypto Community Fund support was historical development grant funding. It does not imply exchange listing, ownership, ongoing financing or commercial endorsement. Founder and original-report author credits are public attributions; do not infer that a legal name and pseudonym identify the same person or infer private affiliations.

The repository's historical [README at the reviewed revision](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/README.md) states no premine, presale, preallocation or predistribution. This records launch distribution claims, not a present ownership audit. Native FACT is not inherently an ERC-20 token.

[MIT licensing](../COPYING), original copyright notices, source history and upstream Bitcoin attribution are preserved. [Upstream v22 notes](release-notes.md#bitcoin-core-v220-archive) describe Bitcoin history; they must not be read as FACTOR release or activation history.

## Further reading

[Project history](https://projectfactor.io/knowledge/history.md) · [Primary-source directory](https://projectfactor.io/knowledge/sources.md)

[Documentation index](README.md) · [Release history](factor-history.md) · [Repository knowledge index](../llms.txt)
