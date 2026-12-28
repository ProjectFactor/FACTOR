# FACTOR RPC reference

FACTOR Core exposes node-local JSON-RPC for chain inspection, mining, wallets and Deadpool. This inventory describes registered FACTOR-specific methods at the reviewed revision.

For public bounty queries or client-scoped hosted requests, start with the [Gateway REST and MCP quickstart](https://projectfactor.io/agent-integration) and [agent guide](https://projectfactor.io/docs/agents). Those hosted interfaces are separate from the authenticated node-local RPC methods below.

Reviewed source: [`e224c5277`](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/chainparams.cpp), version fields 6.0.43; documentation review December 2, 2026. This is a descriptive engineering reference. The applicable implementation and validated chain state determine active behavior; release publication alone does not prove activation.

**Port status:** The cited review records earlier FACTOR RPC behavior. The v32.1 integration is merged into `main`; the checked-out source adds a `deadpool_fee` BIP9 deployment and RPC support. Its presence in source does not establish activation on mainnet or testnet. Query the node's `getdeploymentinfo` result before using the activated workflow.

## Authentication and versioning

Run `factornd` and use `factorn-cli`; the configuration file remains `factorn.conf`. The daemon enables RPC; GUI builds use `-server` to enable it. Same-user CLI calls use the network data directory's `.cookie` by default. For static integrations use [rpcauth](../share/rpcauth/README.md). Keep RPC on loopback or a secured private connection; it can spend wallet funds and is not an encrypted, hardened public API. See [JSON-RPC security](JSON-RPC-interface.md), [configuration](bitcoin-conf.md) and [build guidance](build-unix.md).

Query `getnetworkinfo` for the node version and `help <method>` for its actual schema. Do not apply Bitcoin Core's major-version deprecation promises as FACTOR policy. The December 2 v22 documentation review inspected these signatures in source because pre-existing binaries lacked `libboost_system.so.1.83.0`. The separately built v32 validation binaries have run; see the [integration audit](factor-v32-release-audit.md).

## Registered Deadpool methods

Decimal integers are JSON **strings** to avoid precision loss; hashes/transaction bytes are hex strings. Amounts accept JSON numbers or decimal strings via `AmountFromValue`, measured in FACT. Optional arguments appear in brackets. Entry and announcement construction return hex; claim construction returns an object containing `hex`. None of these methods broadcasts automatically.

| Signature | Return and behavior |
| --- | --- |
| `getdeadpoolid n` | Hex identifier: SHA256 of canonical Script integer serialization, displayed as `uint256`. Checks the integer range; does not require activation. |
| `getdeadpoolentry deadpoolid` | Object: `n` string, `bits` number, `deadpoolid`, `bounty` FACT amount, `entries` array and `announcements` array. Announcement records indicate whether fee metadata is indexed. Requires Deadpool activation and index. |
| `listdeadpoolentries [num_blocks=1000] [limit=1000] [include_claimed=false] [include_announced=true]` | Array of objects with `deadpoolid`, `bounty` FACT amount, numeric `entries` and `announcements`. Discovery uses recent entry heights, not a complete unbounded marketplace view. |
| `createdeadpoolentry amount n` | Unfunded, unsigned entry transaction template. Requires activation. |
| `announcedeadpoolclaim burn_amount address entry_n solution [fee]` | Unfunded, unsigned announcement template. Before `deadpool_fee` activation, retains the earlier bare format and rejects `fee`. From activation, adds mandatory paired fee metadata. Omitted `fee` uses four times the current node policy cost of the prospective complete claim; an exact supplied fee must meet current policy and leave a valid payout. Both choices require confirmed unspent bounty outputs and a current Deadpool index. |
| `claimdeadpooltxs inputs to_address solution [legacy=false] [claim_fee]` | Claim result for explicit bounty outpoints. `inputs` is an array of objects with hex `txid` and numeric `vout`. After fee activation, omitted `claim_fee` selects the lowest eligible mature committed fee; an exact supplied FACT amount selects a matching commitment. `legacy=true` uses a still-eligible pre-activation announcement and only pre-activation bounty outputs; it cannot be combined with `claim_fee`. |
| `claimdeadpoolid deadpoolid to_address solution [legacy=false] [claim_fee]` | Claim result selecting indexed entry outputs still in the UTXO set. Fee selection and legacy restrictions match `claimdeadpooltxs`. |

`getdeadpoolentry.entries` supplies `txid`, `vout`, `amount`, `height`, `claimed`, with optional `claim_height`, `claim_blockhash`, `claim_txid`, `solution`. Announcement records supply `txid`, `vout`, `burn_amount`, `height`, `fee_committed`, and, when paired metadata is indexed, `claim_fee` and `fee_commitment`. Its top-level `bounty` sums all indexed entry values, including claimed values. `listdeadpoolentries` excludes claimed values by default but announcement filtering considers indexed announcement existence, not necessarily a presently mature commitment. Reorgs and asynchronous indexing limit discovery accuracy.

Before fee activation, both claim helpers use 10 base units per estimated byte and reject `claim_fee`. After activation, that legacy calculation is available only with `legacy=true`, old-only bounty inputs and a still-valid pre-activation announcement. The default strict claim uses the lowest eligible exact committed fee `F` from a mature post-activation announcement: for bounty-only inputs totaling `B`, its single payout is `B − F`. An explicit `claim_fee` selects an existing eligible commitment; it does not change an announcement. One announcement can cover all eligible bounties for the same `N`; a later bounty increases the payout by its full value while `F` stays fixed. No child fee transaction is required. The 4× default is an announcement-time quote, not a consensus minimum or a future relay guarantee.

Both claim helpers return `{hex, selected_fee, announcements, warning?}`. Each `announcements` item is mature and matches the requested `N`, factor, payout address and bounty-only fee constraints; it includes `txid`, `vout`, `height`, `fee`, `selected`, and a complete `factorn-cli` command using that fee as argument five. `warning` appears when more than one matching announcement is available. Equal-fee announcements have the same claim command because claims do not identify announcement outpoints. These commands use the node's default network and data directory unless the caller supplies CLI options. A committed fee is fixed even if later bounties enlarge the claim; current relay policy may still reject a claim. Decode and assess the returned `hex` before broadcasting. Callers that previously consumed a bare claim hex string must now read the `hex` field.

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
# After fee activation, an optional fifth amount sets the exact claim fee.
# Fund, sign and broadcast the announcement; wait for an eligible height.
claimdeadpooltxs [{"txid":"<entry txid>","vout":0}] "<same payout address>" "<same divisor>"
# The claim result includes hex and any matching fee choices. To select one:
claimdeadpooltxs [{"txid":"<entry txid>","vout":0}] "<same payout address>" "<same divisor>" false <committed fee in FACT>
# Only while a pre-activation announcement is still eligible, an old-only
# claim may use a fourth argument: true.
# Decode and validate the result's hex before sendrawtransaction.
```

Funding/signing uses a loaded wallet and available funds. Bounty publication and announcement burns move or destroy real value when broadcast and confirmed. Review [Deadpool](factor-deadpool.md) for the actual inclusive window and public-data behavior.
When broadcasting an announcement, set `sendrawtransaction`'s third argument, `maxburnamount`, at least as high as its burn output; the default zero limit refuses the burn.

## Mining and chain interfaces

| Signature | FACTOR-specific interpretation |
| --- | --- |
| `getblocktemplate [template_request]` | Request object accepts `rules`, e.g. `{"rules":["segwit"]}`; follow required active rules. Returns numeric integer `bits` and `target`, `merkleroothash`, `mintime=parent time+1`, `maxtime=local time+30 seconds`, the legacy `noncerange` string, `coinbasevalue` in base units, transactions and deployment data. These FACTOR fields are restored in the v32 port; see the [mining tests](../test/functional/mining_basic.py). |
| `submitblock hexdata [dummy]` | Full FACTOR serialized block; returns JSON null on acceptance or a rejection/status string, or raises a decoding/validation error. Valid factorization alone is insufficient. |
| `submitheader hexdata` | FACTOR serialized header; throws on invalidity, returns null on success. |
| `getnetworkhashps [nblocks=120] [height=-1]` | Number derived from chainwork difference / timestamp span; inherited name is not a literal hash-rate measurement. |
| `getblockchaininfo` | Chain state, integer `bits`, and chainwork. The v32 port reports deployment state through `getdeploymentinfo`. |
| `getdeploymentinfo [blockhash]` | Reports FACTOR buried activations and the interim DAA, ASERT and `deadpool_fee` BIP9 states. `deadpool_fee` signals on bit 23 with a 95% threshold: mainnet 639/672, testnet 274/288 and regtest 31/32. Mainnet starts at median time 1798078712 with minimum activation height 186450; testnet starts at 1798089431 with a low minimum height 22 based only on local synthetic chain data, not a live testnet tip. Both public-network deployments have no timeout. Its `interim_daa` BIP9 status can remain active after the time-limited difficulty rule expires; check the [deployment gate](../src/deploymentstatus.h) for the effective rule. |

`getmininginfo`, fee estimation, raw transaction, wallet and networking RPCs are inherited interfaces with FACTOR-specific data. They remain version-dependent; consult registered help and [raw transaction source](../src/rpc/rawtransaction.cpp) or [wallet source](../src/wallet/rpc/wallet.cpp). REST is separate and unauthenticated; see [REST reference](REST-interface.md).

Evidence: [`RegisterDeadpoolRPCCommands`](../src/rpc/deadpool.cpp), [`RegisterMiningRPCCommands`](../src/rpc/mining.cpp), [`blockchain.cpp`](../src/rpc/blockchain.cpp), [Deadpool RPC tests](../test/functional/rpc_deadpool.py).

## Further reading

[Developer knowledge](https://projectfactor.io/knowledge/developer-reference.md) · [Website integration reference](https://projectfactor.io/docs/rpc)

[Documentation index](README.md) · [Release history](factor-history.md) · [Repository knowledge index](../llms.txt)
