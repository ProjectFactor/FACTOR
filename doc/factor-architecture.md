# FACTOR architecture

FACTOR Core implements an independent UTXO blockchain whose principal mining workload is integer factorization. FACT is its native coin. FACT0RN and FACTØRN refer to the same project lineage.

Reviewed source: [`e224c5277`](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/chainparams.cpp), version fields 6.0.43; documentation review December 2, 2026. This is a descriptive engineering reference. The applicable implementation and validated chain state determine active behavior; release publication alone does not prove activation.

**Port status:** This page records the cited FACTOR v22-derived rule or service review. The checked-out v32.1 integration is guarded and pre-release; follow [its audit](factor-v32-release-audit.md) and current source for port-specific behavior. No v32 network activation is implied.

## Components and trust boundaries

The deployed implementation descends from Bitcoin Core v22.0; this guarded port uses Bitcoin Core v32.1 infrastructure. It retains transaction inputs and outputs, Script, peer networking, a mempool, block storage, wallets and local JSON-RPC. Its network, proof of work, header, difficulty, chainwork, subsidy and Deadpool rules differ from Bitcoin. Bitcoin nodes and miners cannot validate or mine FACTOR by using Bitcoin consensus rules.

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

Hosted contract review: December 6, 2026, separately from the Core source review above. The live Streamable HTTP MCP server at `https://projectfactor.io/mcp` is [listed on Glama](https://glama.ai/mcp/connectors/io.projectfactor/integer-factorization-as-a-service). Its 12 tools match the REST operations in the [OpenAPI specification](https://projectfactor.io/api/v1/openapi.json); see the [operation directory](factor-ifaas.md#hosted-gateway-rest-and-mcp).

Public bounty listing through REST or MCP uses `claim_status`, `sort_by`, `sort_order`, `limit` and `offset` to filter and sort indexed observations before pagination. Bounty responses include `bounty_id`, `bit_size` and `first_entry_block_height`; `date` order uses the earliest indexed native funding-entry block height. `solved` means a native claim is recorded. Missing sort observations come last in either direction, with native bounty ID ascending as the tie-breaker. Follow `next_offset` with unchanged options until null; `total` is the filtered count. Offset pages can shift when the index changes, and observed FACT rewards are not exact settlement quotes. The [live capabilities](https://projectfactor.io/api/v1/capabilities) advertise this contract as `bounty_listing`. No observation timestamp or freshness SLA is supplied; a null `disclosed_divisor` does not establish that an integer is unfactorable or an output currently spendable.

Gateway's client-scoped REST and MCP interfaces let AI agents create bounty requests, retrieve invoices, submit wallet-authorized payments, and monitor payment and publication. Request creation requires a bearer token and stable idempotency key; neither creation nor invoice retrieval moves funds. For USDC payment on Base via x402, the wallet owner approves the invoice and signs locally; `submit_payment` can initiate settlement of that signed authorization. Payment availability comes from live capabilities. An operator handles native publication after payment verification. The Gateway request UUID, Base payment transaction ID, native publication transaction ID and native Deadpool ID identify different records. Solvers use native Core RPC to announce divisors and claim eligible rewards; these transactions are outside the current Gateway MCP tool inventory.

A bearer token scopes access to private Gateway request records. It does not make a subsequently published native bounty confidential: native bounty integers, related transactions and disclosed results are public. See the [Gateway agent integration guide](https://projectfactor.io/agent-integration).

## Trace a claim

For mining, follow [`gHash` and `CheckProofOfWork`](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/pow.cpp) into contextual validation and [`GetBlockProof`](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/chain.cpp). For a bounty, follow [`RegisterDeadpoolRPCCommands`](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/rpc/deadpool.cpp), Script verification and `DeadpoolClaimIsAnnounced` into block connection. Start with [consensus](factor-consensus.md), [Deadpool](factor-deadpool.md) and [RPC](factor-rpc.md). Existing evidence includes [PoW unit tests](../src/test/pow_tests.cpp), [Deadpool unit tests](../src/test/deadpool_tests.cpp) and [functional lifecycle tests](../test/functional/feature_deadpool.py).

## Further reading

[Identity](https://projectfactor.io/knowledge/identity.md) · [Ecosystem](https://projectfactor.io/knowledge/ecosystem.md)

[Documentation index](README.md) · [Release history](factor-history.md) · [Repository knowledge index](../llms.txt)
