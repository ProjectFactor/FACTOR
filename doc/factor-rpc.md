# FACTOR RPC reference

FACTOR Core exposes node-local JSON-RPC for chain inspection, mining, wallets and Deadpool. This inventory describes registered FACTOR-specific methods at the reviewed revision.

For public bounty queries or client-scoped hosted requests, start with the [Gateway REST and MCP quickstart](https://projectfactor.io/agent-integration) and [agent guide](https://projectfactor.io/docs/agents). Those hosted interfaces are separate from the authenticated node-local RPC methods below.

Reviewed source: [`e224c5277`](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/chainparams.cpp), version fields 6.0.43; documentation review December 2, 2026. This is a descriptive engineering reference. The applicable implementation and validated chain state determine active behavior; release publication alone does not prove activation.

**Port status:** This page records the cited FACTOR v22-derived rule or service review. The checked-out v32.1 integration is guarded and pre-release; follow [its audit](factor-v32-release-audit.md) and current source for port-specific behavior. No v32 network activation is implied.

## Authentication and versioning

On a released v22 node or in an isolated v32 validation environment, run `factornd` and use `factorn-cli`; the configuration file remains `factorn.conf`. The guarded v32 production daemon currently refuses startup. The daemon enables RPC; GUI builds use `-server` to enable it. Same-user CLI calls use the network data directory's `.cookie` by default. For static integrations use [rpcauth](../share/rpcauth/README.md). Keep RPC on loopback or a secured private connection; it can spend wallet funds and is not an encrypted, hardened public API. See [JSON-RPC security](JSON-RPC-interface.md), [configuration](bitcoin-conf.md) and [build guidance](build-unix.md).

Query `getnetworkinfo` for the node version and `help <method>` for its actual schema. Do not apply Bitcoin Core's major-version deprecation promises as FACTOR policy. The December 2 v22 documentation review inspected these signatures in source because pre-existing binaries lacked `libboost_system.so.1.83.0`. The separately built v32 validation binaries have run; see the [integration audit](factor-v32-release-audit.md).

## Registered Deadpool methods

Decimal integers are JSON **strings** to avoid precision loss; hashes/transaction bytes are hex strings. Amounts accept JSON numbers or decimal strings via `AmountFromValue`, measured in FACT. Optional arguments appear in brackets. All construction methods return hex rather than broadcasting automatically.

| Signature | Return and behavior |
| --- | --- |
| `getdeadpoolid n` | Hex identifier: SHA256 of canonical Script integer serialization, displayed as `uint256`. Checks the integer range; does not require activation. |
| `getdeadpoolentry deadpoolid` | Object: `n` string, `bits` number, `deadpoolid`, `bounty` FACT amount, `entries` array and `announcements` array. Requires activation and index. |
| `listdeadpoolentries [num_blocks=1000] [limit=1000] [include_claimed=false] [include_announced=true]` | Array of objects with `deadpoolid`, `bounty` FACT amount, numeric `entries` and `announcements`. Discovery uses recent entry heights, not a complete unbounded marketplace view. |
| `createdeadpoolentry amount n` | Unfunded, unsigned entry transaction template. Requires activation. |
| `announcedeadpoolclaim burn_amount address entry_n solution` | Unfunded, unsigned announcement template. Validates minimum burn, address and target, and tests divisibility; requires activation. |
| `claimdeadpooltxs inputs to_address solution` | Claim hex for explicit bounty outpoints. `inputs` is an array of objects with hex `txid` and numeric `vout`; requires activation and current UTXOs. |
| `claimdeadpoolid deadpoolid to_address solution` | Claim hex selecting indexed entry outputs that remain in the UTXO set; requires activation and index. |

`getdeadpoolentry.entries` supplies `txid`, `vout`, `amount`, `height`, `claimed`, with optional `claim_height`, `claim_blockhash`, `claim_txid`, `solution`. Announcement records supply `txid`, `vout`, `burn_amount`, `height`. Its top-level `bounty` sums all indexed entry values, including claimed values. `listdeadpoolentries` excludes claimed values by default but announcement filtering considers indexed announcement existence, not necessarily a presently mature commitment. Reorgs and asynchronous indexing limit discovery accuracy.

Both claim helpers use an internal fixed rate of 10 base units per estimated byte. There is no `fee_rate` argument. Decode and assess the actual fee/output before broadcasting; helper construction is not proof that a claim is mature, eligible, confirmed or safe for arbitrary malformed inputs.

## Examples

With a synchronized local node, assuming a CMake build directory named `build`:

```sh
build/bin/factorn-cli getblockchaininfo
build/bin/factorn-cli help createdeadpoolentry
build/bin/factorn-cli listdeadpoolentries 1000 20 false true
build/bin/factorn-cli getdeadpoolid '1461501637330902918203684832716283019655932542977'
```

The final value is a 161-bit illustrative integer; hashing it does not certify that it is composite or create a bounty. Workflow placeholders below are not literal valid arguments:

```text
createdeadpoolentry 1.0 "<decimal N>"
fundrawtransaction "<entry hex>"
signrawtransactionwithwallet "<funded hex>"
sendrawtransaction "<signed hex>"
announcedeadpoolclaim 0.01 "<FACT address>" "<decimal N>" "<proper divisor>"
# Fund, sign and broadcast the announcement; wait for an eligible height.
claimdeadpooltxs [{"txid":"<entry txid>","vout":0}] "<same payout address>" "<same divisor>"
# Decode and validate returned claim before sendrawtransaction.
```

Funding/signing uses a loaded wallet and available funds. Bounty publication and announcement burns move or destroy real value when broadcast and confirmed. Review [Deadpool](factor-deadpool.md) for the actual inclusive window and public-data behavior.

## Mining and chain interfaces

| Signature | FACTOR-specific interpretation |
| --- | --- |
| `getblocktemplate [template_request]` | Request object accepts `rules`, e.g. `{"rules":["segwit"]}`; follow required active rules. Returns numeric integer `bits` and `target`, `merkleroothash`, `mintime=parent time+1`, `maxtime=local time+30 seconds`, the legacy `noncerange` string, `coinbasevalue` in base units, transactions and deployment data. These FACTOR fields are restored in the guarded v32 port; see the [mining tests](../test/functional/mining_basic.py). |
| `submitblock hexdata [dummy]` | Full FACTOR serialized block; returns JSON null on acceptance or a rejection/status string, or raises a decoding/validation error. Valid factorization alone is insufficient. |
| `submitheader hexdata` | FACTOR serialized header; throws on invalidity, returns null on success. |
| `getnetworkhashps [nblocks=120] [height=-1]` | Number derived from chainwork difference / timestamp span; inherited name is not a literal hash-rate measurement. |
| `getblockchaininfo` | Chain state, integer `bits`, and chainwork. The v32 port reports deployment state through `getdeploymentinfo`. |
| `getdeploymentinfo [blockhash]` | The guarded v32 port reports FACTOR buried activations, including Taproot, Deadpool, and hard-difficulty removal, plus the interim DAA and ASERT BIP9 states. Its `interim_daa` BIP9 status can remain active after the time-limited difficulty rule expires; check the [deployment gate](../src/deploymentstatus.h) for the effective rule. |

`getmininginfo`, fee estimation, raw transaction, wallet and networking RPCs are inherited interfaces with FACTOR-specific data. They remain version-dependent; consult registered help and [raw transaction source](../src/rpc/rawtransaction.cpp) or [wallet source](../src/wallet/rpc/wallet.cpp). REST is separate and unauthenticated; see [REST reference](REST-interface.md).

Evidence: [`RegisterDeadpoolRPCCommands`](../src/rpc/deadpool.cpp), [`RegisterMiningRPCCommands`](../src/rpc/mining.cpp), [`blockchain.cpp`](../src/rpc/blockchain.cpp), [Deadpool RPC tests](../test/functional/rpc_deadpool.py).

## Further reading

[Developer knowledge](https://projectfactor.io/knowledge/developer-reference.md) · [Website integration reference](https://projectfactor.io/docs/rpc)

[Documentation index](README.md) · [Release history](factor-history.md) · [Repository knowledge index](../llms.txt)
