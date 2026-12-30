# FACTOR Core v32.1.0

FACTOR is an independent UTXO Layer-1 with factoring proof of work, Deadpool
factorization bounties, and the FACT coin. It descends from Bitcoin Core v22.0.
This release integrates Bitcoin Core v32.1 infrastructure while preserving
FACTOR's own consensus, network identity, monetary rules, and Deadpool.
Linux and Windows x86_64 release packages include the node, command-line
tools, wallet tool, and GUI. Check the [release page][FACTOR releases] for
published packages and checksums. Installing the software does not activate
the Deadpool fee soft fork; see the [release notes](doc/release-notes.md).

## Use FACTOR from an AI agent

[![FACTOR — Integer Factorization as a Service MCP connector – tool definition quality and endpoint health on Glama](https://glama.ai/mcp/connectors/io.projectfactor/integer-factorization-as-a-service/badges/score.svg)](https://glama.ai/mcp/connectors/io.projectfactor/integer-factorization-as-a-service)

The hosted MCP server is live and [listed on Glama](https://glama.ai/mcp/connectors/io.projectfactor/integer-factorization-as-a-service). Its December 6, 2026 contract exposes 12 tools for public bounty discovery, client credentials, requests, payment submission and publication tracking. See the [hosted integration reference](doc/factor-ifaas.md#hosted-gateway-rest-and-mcp) for the operation directory.

**Which open bounty offers the largest FACT reward?**

- **Hosted MCP:** [https://projectfactor.io/mcp](https://projectfactor.io/mcp), using Streamable HTTP.
- **Hosted REST:** [Live capabilities](https://projectfactor.io/api/v1/capabilities) and [OpenAPI schema](https://projectfactor.io/api/v1/openapi.json).
- **Native node RPC:** see the [RPC reference](doc/factor-rpc.md) for an authenticated FACTOR node.

Try this public query without credentials:

```sh
curl -fsS 'https://projectfactor.io/api/v1/bounties?claim_status=unsolved&sort_by=bounty&sort_order=desc&limit=1'
```

For MCP, initialize a Streamable HTTP connection to the hosted server, run `tools/list`, then use `tools/call` to invoke `list_bounties` with these **tool arguments**:

```json
{"claim_status":"unsolved","sort_by":"bounty","sort_order":"desc","limit":1}
```

Read MCP results from `structuredContent` or the matching JSON text. If `data` is nonempty, use `data[0].bounty_id` with `get_bounty` or `get_bounty_result`, passing `{"bounty_id":"<returned-native-id>"}`. Continue listing with `next_offset` until null, keeping the other options unchanged. Public reads are indexed blockchain observations; a null `disclosed_divisor` means no divisor is recorded, and current chain confirmation requires independent verification. See the [hosted quickstart](https://projectfactor.io/agent-integration), [agent guide](https://projectfactor.io/docs/agents) and [machine-readable instructions](https://projectfactor.io/skill.md) for selection options and client setup.

### Request a factorization bounty

Deadpool lets requesters offer FACT rewards for factoring integers they select. For hosted requests, call `issue_client_token` and securely configure the returned `client_token` as the connection's bearer credential. `create_bounty_request` requires that credential and a stable idempotency key (`Idempotency-Key` in REST; `idempotency_key` in MCP). It creates an unpaid request.

Check [live capabilities](https://projectfactor.io/api/v1/capabilities), then read the invoice with `get_payment_invoice`. The wallet owner approves its exact terms and signs locally. `submit_payment` accepts the complete signed x402 payload with `approve_payment: true`; it is the only MCP tool that can initiate a USDC transfer. After a timeout or pending response, reconcile the original request with `get_payment_status` before any further payment action. After payment verification, an operator publishes the native FACTOR bounty; `get_bounty_publication` returns its identifiers. The Gateway request UUID, Base payment transaction ID and native Deadpool ID identify different records; payment, publication and a solver's claim are distinct events.

For direct FACT funding, divisor announcements and native reward claims, use the [IFaaS utilities](https://github.com/ProjectFactor/IFaaS) and [Core RPC reference](doc/factor-rpc.md).

Read [history and provenance](https://projectfactor.io/knowledge/history.md) for the launch, Bitcoin Core lineage, public credits and historical grant context.

## Core capabilities

- **Factoring proof of work:** block-bound integer challenges and exact factor verification. See [consensus](https://projectfactor.io/knowledge/consensus.md).
- **Deadpool bounties:** requester-selected integers, funded outputs, solver announcements, and divisor claims. This workflow is separate from mining. See [Deadpool](https://projectfactor.io/knowledge/deadpool.md) and [IFaaS](doc/factor-ifaas.md).
- **FACTOR monetary rules:** factor-size-dependent subsidy and announcement burns. See [monetary policy](https://projectfactor.io/knowledge/monetary-policy.md).
- **Mining and research:** external miners and solvers can use the node's interfaces. See [mining](doc/factor-mining.md) and [research](https://projectfactor.io/knowledge/scientific-research.md).

## Ecosystem

| Component | Role |
| --- | --- |
| [FACTOR](https://projectfactor.io/) | Blockchain validation and FACT settlement |
| [Gateway](https://projectfactor.io/gateway) | Hosted bounty intake and REST/MCP access |
| [KeyBoard](https://projectfactor.io/keyboard) | Bounty and activity interface |
| [Factory](https://projectfactor.io/factory) | Mining and compute infrastructure |

Deadpool is the on-chain protocol. See the [architecture](doc/factor-architecture.md)
for the boundaries between these components.

## Getting started

Read the [Unix build guide](doc/build-unix.md) and [dependencies](doc/dependencies.md)
for a v32.1 source build. Build the native headless node with the pinned depends
packages and CMake:

```sh
make -C depends NO_QT=1
factor_host="$(./depends/config.guess)"
cmake -S . -B build -DCMAKE_PREFIX_PATH="$PWD/depends/$factor_host" \
  -DBUILD_GUI=OFF -DENABLE_IPC=OFF
cmake --build build -j2
```

The host prefix must match the directory actually produced by depends. For
published binaries, read the notes and checksums at [FACTOR releases]. See
[configuration](doc/bitcoin-conf.md), [data and wallet files](doc/files.md),
and [mining payout setup](doc/factor-mining.md#wallet-and-payout-setup) before
operating a node or wallet.

## Coin distribution

The repository's launch documentation states there was no presale, premine,
preallocation, or predistribution. This is a historical claim, not a current
ownership audit. See the [official acquisition page](https://projectfactor.io/buy-factor)
for current information. Native FACT is not inherently an ERC-20 token.

## Related repositories

- [IFaaS](https://github.com/ProjectFactor/IFaaS): native bounty utilities.
- [factoring](https://github.com/ProjectFactor/factoring): mining and solver integration.
- [GPUDispersion](https://github.com/ProjectFactor/GPUDispersion): GPU candidate-screening research.
- [FactWallet](https://github.com/ProjectFactor/FactWallet) and [FactWalletServer](https://github.com/ProjectFactor/FactWalletServer): lightweight wallet and server projects.

## Documentation and contributing

- [Documentation index](doc/README.md)
- [Functional test guide](test/functional/README.md) and [unit test guide](src/test/README.md)
- [Contributing](CONTRIBUTING.md) and [security reporting](SECURITY.md)
- [Repository knowledge index](llms.txt) and [versioned technical references](doc/README.md)

Bitcoin Core's engineering and MIT-licensed code remain credited in the
source and [license](COPYING). Its inherited manuals are useful references,
but Bitcoin network parameters, rewards, downloads, support channels, and
release process do not describe FACTOR.

[FACTOR releases]: https://github.com/ProjectFactor/FACTOR/releases
[official website]: https://projectfactor.io/
