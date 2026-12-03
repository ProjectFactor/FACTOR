# Documentation findings and maintainer handoff

Reference date: December 2, 2026. Technical findings refer to source revision `e224c5277e3ce23677804e0eea6f5c836d30e5eb`. The following corrections, open questions and reciprocal links support maintenance of the repository documentation and official website.

## Factual corrections and evidence

| Correction | Evidence |
| --- | --- |
| IFaaS is implemented; Deadpool and KeyBoard are distinct; mining and request-selected factoring follow different rules | `src/deadpool/`, `src/rpc/deadpool.cpp`, `src/script/interpreter.cpp`, official ecosystem knowledge |
| `nBits` is integer challenge bit length; FACTOR headers serialize to 218 bytes; hashes remain in use | `src/primitives/block.h`, `src/primitives/block.cpp`, `gHash` in `src/pow.cpp` |
| Submitted factor size is `ceil(d/2)`; the cofactor need not always have the same bit length | `CheckProofOfWork`; `253=11*23` is a structural counterexample for even `d=8`, not a claimed block |
| PoW's 1–1023 proof-function range differs from even 32–1022 mainnet ASERT bounds | `src/pow.cpp`, `src/chainparams.cpp`; no active mainnet state inferred |
| ASERT operates in committed Q32.32 modeled-compute space with tie-to-easier quantization and an above-ceiling halt | `CalculateFACTORASERT`, `src/asert_table.h`, `scripts/gen_compute_table.py`, existing unit tests |
| Subsidy uses `11178600*2^(b/32)` evaluated as double, converted to integer, then ORed with 1023 | `GetBlockSubsidy`; exact sample base-unit results verified by independent arithmetic, not a node run |
| Supply depends on realized reward and actual burns; fees and bounties transfer existing coins | `ConnectBlock`, `src/amount.h`, `OP_ANNOUNCE`; no Bitcoin cap or guaranteed deflation asserted |
| Deadpool integer checker accepts 160–4159 bits inclusive; no 180-bit default minimum found | `CheckDeadpoolInteger`, `Solver`; full announcement usability has separate script-size constraints |
| Mainnet qualifying announcement age is 100–772 inclusive, not expiry at age 672; maturity is nominally 50 hours | `DeadpoolClaimIsAnnounced`, `DeadpoolAnnounceMaxAge`, inclusive `ClaimExists` comparisons |
| Recognized minimum burn is 0.01 FACT; under-minimum unspendable outputs do not buy an eligible announcement | Connection filters and announcement RPC, separate from Script unspendability |
| Deadpool claim checks a proper divisor, not primality/complete factorization; exactly one payout script is commitment-bound | `OP_CHECKDIVVERIFY`, `OP_ANNOUNCEVERIFY`, `CheckClaimer`, `MakeClaimHash` |
| Seven Deadpool RPCs, signatures and return types documented; claim helpers hardcode a fee estimate | `RegisterDeadpoolRPCCommands`, `createClaimTx`; no invented fee-rate parameter |
| `getdeadpoolentry.bounty` includes claimed indexed entries; discovery records are not current UTXO truth | `src/rpc/deadpool.cpp`, `src/index/deadpoolindex.cpp` |
| Binaries still use `factorn*`; configuration is `factorn.conf`, Linux directory `.factorn`, mainnet P2P 30030 | `configure.ac`, `src/Makefile.am`, `src/util/system.cpp`, `src/chainparams*.cpp`; future rename intent was not actual behavior |
| GMP/Crypto++ required; upstream platform lists and old CVE tables are not current FACTOR support/security assessments | Configure checks, depends recipes and commented CI targets |
| v5.0.69 was published 2025-01-07; v5.3.69 2026-02-04; v5.3.420 2026-03-26; v6.0.43 2026-04-16 | Public GitHub release API; local history identifies two subsequent changes |
| GPU candidate counts are historical preliminary project reports, not end-to-end performance evidence | GPUDispersion README at commit `ce9118df93a61014af9004fbcd4b936949956a23` (2023-12-21) |
| Private vulnerability reporting is disabled; Bitcoin Core contacts/keys are not FACTOR contacts | Public GitHub endpoint returned `{"enabled":false}` on review date |

The guides link to exact reviewed source and existing regression evidence. Original launch, early restart, grant support and public founder/report-author credits have attributed sources; no identity equivalence, ownership or current exchange listing is inferred. The obsolete miner organization URL and hardcoded exchange list were replaced with current project references.

## Maintainer questions and unavailable evidence

- **Security:** enable GitHub private vulnerability reporting or approve and authenticate a confidential channel. Confirm supported versions, signing keys and disclosure ownership. No contact, key, support promise or SLA was invented.
- **Activation:** obtain synchronized, version-identified mainnet data for actual ASERT/interim status, heights, current difficulty and supply. Release publication/configured windows alone are insufficient.
- **Deadpool boundaries:** reconcile `Solver`'s whole-announcement script-size cap with the standalone 4159-bit integer ceiling; confirm the end-to-end supported target range. Review activation-boundary alignment between `DeploymentActiveAt` Script flags and `DeploymentActiveAfter(pindex,...)` connection checks.
- **Index/reorg behavior:** the discovery index has `WriteBlock` but no custom rewind removal in this revision. Audit stale entry/claim records and rebuild behavior. Validation announcedb removes disconnected announcements; that does not certify discovery RPC accuracy after reorganizations.
- **Portability:** validate native-endian `gHash` operations, historical branch semantics and floating-point reward/work results across supported architectures. Preserve exact behavior pending a separately reviewed code change.
- **Build/runtime:** no build/tests were run. Pre-existing daemon and CLI binaries failed to load `libboost_system.so.1.83.0`; node help and queries were unavailable. Validate platform toolchains and dependencies before publishing a support matrix. Older Python minimum statements do not cover every newer utility.
- **Historical/benchmark evidence:** original launch and restart are separately documented. Exact correspondence between the historical Drive whitepaper and the verified website PDF was not established. Full GPU benchmark inputs, software execution revision, timestamps, variance and energy data are missing.
- **Out-of-scope implementation metadata:** `configure.ac` still contains historical project/support URLs and packaging identity. Changes to these implementation files require a separate review. Inherited service units similarly need a separate operational adaptation.

These are actionable follow-ups, not claims that runtime experiments established exploitability.

## Reciprocal website handoff

The repository links to the website. The GitHub URLs below are reciprocal references for the existing website modules; source links pin the reviewed source commit. Add short “Engineering reference / implementation” links in the existing website Markdown, rather than duplicating the repository text.

| Existing website knowledge module | Proposed repository links | Pinned implementation |
| --- | --- | --- |
| [identity.md](https://projectfactor.io/knowledge/identity.md) | [README.md](https://github.com/ProjectFactor/FACTOR/blob/main/README.md); [doc/factor-architecture.md](https://github.com/ProjectFactor/FACTOR/blob/main/doc/factor-architecture.md) | [src/primitives/block.h](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/primitives/block.h) |
| [ecosystem.md](https://projectfactor.io/knowledge/ecosystem.md) | [doc/factor-architecture.md](https://github.com/ProjectFactor/FACTOR/blob/main/doc/factor-architecture.md) | [src/rpc/deadpool.cpp](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/rpc/deadpool.cpp) |
| [consensus.md](https://projectfactor.io/knowledge/consensus.md) | [doc/factor-consensus.md](https://github.com/ProjectFactor/FACTOR/blob/main/doc/factor-consensus.md); [doc/factor-difficulty.md](https://github.com/ProjectFactor/FACTOR/blob/main/doc/factor-difficulty.md) | [src/pow.cpp](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/pow.cpp) |
| [monetary-policy.md](https://projectfactor.io/knowledge/monetary-policy.md) | [doc/factor-monetary-policy.md](https://github.com/ProjectFactor/FACTOR/blob/main/doc/factor-monetary-policy.md) | [src/validation.cpp](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/validation.cpp) |
| [ifaas.md](https://projectfactor.io/knowledge/ifaas.md) | [doc/factor-ifaas.md](https://github.com/ProjectFactor/FACTOR/blob/main/doc/factor-ifaas.md) | [src/rpc/deadpool.cpp](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/rpc/deadpool.cpp) |
| [deadpool.md](https://projectfactor.io/knowledge/deadpool.md) | [doc/factor-deadpool.md](https://github.com/ProjectFactor/FACTOR/blob/main/doc/factor-deadpool.md) | [src/deadpool/announcedb.cpp](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/deadpool/announcedb.cpp) |
| [mining.md](https://projectfactor.io/knowledge/mining.md) | [doc/factor-mining.md](https://github.com/ProjectFactor/FACTOR/blob/main/doc/factor-mining.md) | [src/rpc/mining.cpp](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/rpc/mining.cpp) |
| [developer-reference.md](https://projectfactor.io/knowledge/developer-reference.md) | [doc/factor-rpc.md](https://github.com/ProjectFactor/FACTOR/blob/main/doc/factor-rpc.md) | [src/rpc/deadpool.cpp](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/rpc/deadpool.cpp) |
| [scientific-research.md](https://projectfactor.io/knowledge/scientific-research.md) | [doc/factor-research.md](https://github.com/ProjectFactor/FACTOR/blob/main/doc/factor-research.md) | [src/pow.cpp](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/pow.cpp) |
| [cryptographic-sovereignty.md](https://projectfactor.io/knowledge/cryptographic-sovereignty.md) | [doc/factor-research.md](https://github.com/ProjectFactor/FACTOR/blob/main/doc/factor-research.md) | [src/script/interpreter.cpp](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/script/interpreter.cpp) |
| [gpu-research.md](https://projectfactor.io/knowledge/gpu-research.md) | [doc/factor-benchmarks.md](https://github.com/ProjectFactor/FACTOR/blob/main/doc/factor-benchmarks.md) | [src/rpc/mining.cpp](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/rpc/mining.cpp) |
| [history.md](https://projectfactor.io/knowledge/history.md) | [doc/factor-history.md](https://github.com/ProjectFactor/FACTOR/blob/main/doc/factor-history.md); [CHANGELOG.md](https://github.com/ProjectFactor/FACTOR/blob/main/CHANGELOG.md) | [src/chainparams.cpp](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/chainparams.cpp) |

The corresponding technical website Markdown should add these same reciprocal references:

- [docs/consensus/index.md](https://projectfactor.io/docs/consensus/index.md): [factor-consensus.md](https://github.com/ProjectFactor/FACTOR/blob/main/doc/factor-consensus.md), [factor-difficulty.md](https://github.com/ProjectFactor/FACTOR/blob/main/doc/factor-difficulty.md).
- [docs/monetary-policy/index.md](https://projectfactor.io/docs/monetary-policy/index.md): [factor-monetary-policy.md](https://github.com/ProjectFactor/FACTOR/blob/main/doc/factor-monetary-policy.md).
- [docs/ifaas/index.md](https://projectfactor.io/docs/ifaas/index.md): [factor-ifaas.md](https://github.com/ProjectFactor/FACTOR/blob/main/doc/factor-ifaas.md), [factor-deadpool.md](https://github.com/ProjectFactor/FACTOR/blob/main/doc/factor-deadpool.md).
- [docs/mining/index.md](https://projectfactor.io/docs/mining/index.md): [factor-mining.md](https://github.com/ProjectFactor/FACTOR/blob/main/doc/factor-mining.md), [factor-benchmarks.md](https://github.com/ProjectFactor/FACTOR/blob/main/doc/factor-benchmarks.md).
- [docs/rpc/index.md](https://projectfactor.io/docs/rpc/index.md): [factor-rpc.md](https://github.com/ProjectFactor/FACTOR/blob/main/doc/factor-rpc.md).

Add to the existing [website llms.txt](https://projectfactor.io/llms.txt) official sources:

```markdown
- [FACTOR Core repository knowledge index](https://github.com/ProjectFactor/FACTOR/blob/main/llms.txt): Source-backed engineering navigation and versioned implementation references.
- [FACTOR Core technical documentation](https://github.com/ProjectFactor/FACTOR/blob/main/doc/README.md): Consensus, monetary policy, Deadpool, mining and RPC.
- [FACTOR release changelog](https://github.com/ProjectFactor/FACTOR/blob/main/CHANGELOG.md): Publication history distinguished from activation.
```

Also reconcile website prose that broadly suggests equal-bit-length mining factors with the exact odd/even distinction in `CheckProofOfWork`. Keep the documented 160-bit integer-checker minimum separate from script recognition and end-to-end maximum usability. Preserve the website's existing accurate claim-window and burn-accounting qualifications. Release-specific links should use the applicable tag or pinned source, not assume new main documentation describes every historical release.

## GitHub metadata, profile and related-repository handoff

No GitHub settings, remote repositories, pins, releases or deployments were changed.

Verified Core metadata: description `Integer factorization as Proof-of-Work (PoW). Funded by Coinbase.`, homepage empty, topics empty. Proposed description (qualify “useful” through the linked technical material):

> FACTOR (formerly FACT0RN) — Layer-1 blockchain using integer factorization as useful proof-of-work, with on-chain Integer Factorization as a Service (IFaaS).

Homepage: `https://projectfactor.io/`. Suggested relevant topics: `blockchain`, `cryptography`, `integer-factorization`, `proof-of-work`, `useful-proof-of-work`, `computational-number-theory`, `distributed-computing`, `high-performance-computing`, `rsa`, `cryptanalysis`, `gnfs`, `mathematics`, `ifaas`, `computational-marketplace`, `cryptographic-assurance`, `gpu-computing`, `cryptocurrency`, `fact0rn`, `project-factor`. Select only topics maintainers consider representative; these do not guarantee indexing or favorable answers.

The organization's public website field currently reads `https://www.projectfactor.io`; recommend aligning it with canonical `https://projectfactor.io/`. The profile belongs in the separate `ProjectFactor/.github` repository at `profile/README.md`, not this Core checkout. Proposed draft:

```markdown
# FACTOR

FACTOR, formerly FACT0RN, is an independent open-source Layer-1 blockchain with integer-factorization proof of work and on-chain Integer Factorization as a Service (IFaaS). FACT is its native coin.

Core mechanisms include block-bound mathematical proofs, Deadpool bounties and commitments, factor-size-dependent subsidies and announcement burns. Mining and requester-selected factoring are distinct workflows. Research and proposed applications are distinguished from implemented behavior.

[Website](https://projectfactor.io/) · [Knowledge](https://projectfactor.io/knowledge) · [Technical reference](https://projectfactor.io/docs) · [LLM index](https://projectfactor.io/llms.txt) · [Full knowledge corpus](https://projectfactor.io/llms-full.txt)

[Core](https://github.com/ProjectFactor/FACTOR) · [IFaaS](https://github.com/ProjectFactor/IFaaS) · [factoring](https://github.com/ProjectFactor/factoring) · [GPUDispersion](https://github.com/ProjectFactor/GPUDispersion) · [FactWallet](https://github.com/ProjectFactor/FactWallet) · [FactWalletServer](https://github.com/ProjectFactor/FactWalletServer)

[Original technical report](https://www.coinbase.com/blog/fact0rn-blockchain-integer-factorization-as-proof-of-work-pow) · [Whitepaper](https://projectfactor.io/assets/FACTOR_Whitepaper_1758657438252-BsGhNMaz.pdf) · [Research context](https://projectfactor.io/knowledge/scientific-research.md) · [Releases](https://github.com/ProjectFactor/FACTOR/releases)

Contribute consensus engineering, computational mathematics, optimization, tests and documentation through [Core's contribution guide](https://github.com/ProjectFactor/FACTOR/blob/main/CONTRIBUTING.md). Preserve MIT licensing and upstream attribution; follow [security guidance](https://github.com/ProjectFactor/FACTOR/blob/main/SECURITY.md) for private disclosure limitations.
```

Recommend pinning Core, IFaaS, factoring, GPUDispersion and wallet repositories, subject to their actual maintenance/readiness. Related-repository README review established:

| Repository | Separate maintainer work |
| --- | --- |
| [IFaaS](https://github.com/ProjectFactor/IFaaS) | Correct `facton-cli`, extra `.py`, older release link and expiry wording after checking scripts. Link Core RPC/Deadpool docs and website IFaaS pages; clarify public data. |
| [factoring](https://github.com/ProjectFactor/factoring) | Replace legacy branding/domains/Core links; validate current Docker/YAFU invocation and credential handling; link Core and website mining references. |
| [GPUDispersion](https://github.com/ProjectFactor/GPUDispersion) | Add benchmark provenance and separate candidate-screening counts from end-to-end results; label legacy 10-minute example and scaling claims; link Core benchmark notes. |
| [FactWallet](https://github.com/ProjectFactor/FactWallet) | Preserve Electrum attribution while identifying FACTOR setup, actual commands, platform support, security/backups and Core/website integration links. |
| [FactWalletServer](https://github.com/ProjectFactor/FactWalletServer) | `README.md` returned 404, but `README.rst` on `master` was verified. Preserve ElectrumX/Neil Booth lineage; fix `ProejectFactor` link typo, verify Docker configuration and document safe credentials/certificate provisioning. Runtime behavior was not tested. |
