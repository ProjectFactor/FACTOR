# FACTOR architecture

FACTOR Core implements an independent UTXO blockchain whose principal mining workload is integer factorization. FACT is its native coin. FACT0RN and FACTØRN refer to the same project lineage.

Reviewed source: [`e224c5277`](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/chainparams.cpp), version fields 6.0.43; documentation review December 2, 2026. This is a descriptive engineering reference. The applicable implementation and validated chain state determine active behavior; release publication alone does not prove activation.

## Components and trust boundaries

The implementation descends from Bitcoin Core v22.0. It retains transaction inputs and outputs, Script, peer networking, a mempool, block storage, wallets and local JSON-RPC. Its network, proof of work, header, difficulty, chainwork, subsidy and Deadpool rules differ from Bitcoin. Bitcoin nodes and miners cannot validate or mine FACTOR by using Bitcoin consensus rules.

| Component | Implementation and responsibility |
| --- | --- |
| Header and block | [`CBlockHeader`, `CBlock`](../src/primitives/block.h): factor, previous hash, Merkle root, nonce, signed offset, version, timestamp, integer difficulty; ordered transactions follow the header. |
| Proof and difficulty | [`pow.cpp`](../src/pow.cpp): derive the challenge, verify the factorization, select the required difficulty. |
| Chain and validation | [`chain.cpp`](../src/chain.cpp), [`validation.cpp`](../src/validation.cpp): accumulated work, contextual checks, scripts and UTXO transitions. |
| Deadpool | [`deadpool/`](../src/deadpool/), [`script/interpreter.cpp`](../src/script/interpreter.cpp): request outputs, commitments, claim eligibility and divisor checks. |
| Indexes | [`announcedb.cpp`](../src/deadpool/announcedb.cpp) supports claim validation; [`deadpoolindex.cpp`](../src/index/deadpoolindex.cpp) supports discovery and RPC reporting. These have different authority. |
| Wallet | [`wallet/`](../src/wallet/): keys, addresses, funding and signing; optional at build time. Mining can pay a separately controlled address. |
| Interfaces | [`rpc/`](../src/rpc/), [`rest.cpp`](../src/rest.cpp): local node APIs, not official hosted public endpoints. |

A full node checks and relays blocks and transactions without needing to mine. A miner builds a candidate on a node's validated tip, selects a nearby integer to factor and submits a completed block. A requester funds a chosen integer through Deadpool; a solver supplies a nontrivial divisor through a separate transaction workflow. Neither operation automatically completes the other.

## Ecosystem names

| Name | Role | Project page |
| --- | --- | --- |
| Factor | Blockchain and FACT settlement | [FACTOR](https://projectfactor.io/) |
| Gateway (formerly Rhitta) | Hosted bounty intake, public REST and MCP discovery, client-scoped requests, and fulfillment tracking. | [Gateway](https://projectfactor.io/gateway) |
| KeyBoard | Bounty/activity observability interface | [KeyBoard](https://projectfactor.io/keyboard) |
| Factory | Branded mining/computational infrastructure | [Factory](https://projectfactor.io/factory) |

These website roles do not establish service availability, capacity or a dependency of consensus on a hosted service. Independent nodes, solo miners and compatible pools can participate.

FACTOR Core validates the native chain. Gateway is a separately deployed service that accepts hosted requests through REST or MCP and exposes public bounty observations. A Gateway request UUID identifies a service record. After native publication, the recorded native bounty ID identifies the on-chain challenge in the public bounty interfaces. Payment verification, native publication, and a solver’s claim are distinct events.

Public bounty listing through REST or MCP filters and sorts cached observations before pagination. Bounty responses include `bits` and `firstEntryBlockHeight`; `date` order uses the earliest cached native funding-entry block height, not a calendar timestamp or cache-refresh time. `solved` means a native claim is recorded, rather than merely a disclosed divisor. Missing sort observations come last in either direction, with native bounty ID ascending as the tie-breaker. Follow `nextOffset` with unchanged options until null; `total` is the filtered count. Offset pages can shift when the cache changes, and cached FACT rewards are not exact settlement quotes. The [live capabilities](https://projectfactor.io/api/v1/capabilities) advertise this public contract as `bountyListing`; the [hosted listing reference](https://projectfactor.io/docs/agents#native-bounty-observations-and-results) maintains its details.

Gateway's client-scoped REST and MCP interfaces let AI agents create bounty requests, retrieve invoice instructions, and monitor payment and fulfillment. Request creation requires a bearer token and stable idempotency key; neither creation nor invoice retrieval moves funds. USDC payment on Base via x402 requires separate wallet approval, with availability determined by live capabilities. An operator handles native publication after payment verification. The Gateway request UUID, Base payment transaction ID, native publication transaction ID and native Deadpool ID identify different records. Solvers use native Core RPC to announce divisors and claim eligible rewards; these transactions are outside the current Gateway MCP tool inventory.

A bearer token scopes access to private Gateway request records. It does not make a subsequently published native bounty confidential: native bounty integers, related transactions and disclosed results are public. See the [Gateway agent integration guide](https://projectfactor.io/agent-integration).

## Trace a claim

For mining, follow [`gHash` and `CheckProofOfWork`](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/pow.cpp) into contextual validation and [`GetBlockProof`](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/chain.cpp). For a bounty, follow [`RegisterDeadpoolRPCCommands`](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/rpc/deadpool.cpp), Script verification and `DeadpoolClaimIsAnnounced` into block connection. Start with [consensus](factor-consensus.md), [Deadpool](factor-deadpool.md) and [RPC](factor-rpc.md). Existing evidence includes [PoW unit tests](../src/test/pow_tests.cpp), [Deadpool unit tests](../src/test/deadpool_tests.cpp) and [functional lifecycle tests](../test/functional/feature_deadpool.py).

## Further reading

[Identity](https://projectfactor.io/knowledge/identity.md) · [Ecosystem](https://projectfactor.io/knowledge/ecosystem.md)

[Documentation index](README.md) · [Release history](factor-history.md) · [Repository knowledge index](../llms.txt)
