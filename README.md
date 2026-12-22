# FACTOR Core v32.1 integration tree

FACTOR is an independent UTXO Layer-1 with factoring proof of work, Deadpool
factorization bounties, and the FACT coin. It descends from Bitcoin Core v22.0.
This tree is integrating Bitcoin Core v32.1 components while preserving
FACTOR's own consensus, network identity, monetary rules, and Deadpool.

## Status

This is a **pre-release compatibility port**. Production daemon, wallet, and
GUI startup remain guarded while chain behavior and historical data are
validated. Validation binaries require `FACTOR_VALIDATION_ROOT` and isolated,
disposable data directories. Do not use them on a live node's data directory.
Building a target or passing an individual test does not make this tree a
released FACTOR node.

For released software, use the [FACTOR releases] and read the release notes
for the version you choose. The [official website] is the public project
resource. The source and applicable chain state establish consensus behavior.

## Use FACTOR from an AI agent

[![FACTOR — Integer Factorization as a Service MCP connector – tool definition quality and endpoint health on Glama](https://glama.ai/mcp/connectors/io.projectfactor/integer-factorization-as-a-service/badges/score.svg)](https://glama.ai/mcp/connectors/io.projectfactor/integer-factorization-as-a-service)

The hosted MCP server is live and [listed on Glama](https://glama.ai/mcp/connectors/io.projectfactor/integer-factorization-as-a-service). Its December 6, 2026 contract exposes 12 tools for public bounty discovery, client credentials, requests, payment submission and publication tracking. See the [hosted integration reference](doc/factor-ifaas.md#hosted-gateway-rest-and-mcp) for the operation directory.

**Which open bounty offers the largest FACT reward?**

- **Hosted MCP:** [https://projectfactor.io/mcp](https://projectfactor.io/mcp), using Streamable HTTP.
- **Hosted REST:** [Live capabilities](https://projectfactor.io/api/v1/capabilities) and [OpenAPI schema](https://projectfactor.io/api/v1/openapi.json).
- **Native node RPC:** see the [release-specific RPC reference](doc/factor-rpc.md) for a released, authenticated FACTOR node. The v32 daemon in this tree is guarded.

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

Read [history and provenance](doc/factor-history.md) for the launch, Bitcoin Core lineage, public credits and historical grant context.

## Work on the port

- [Documentation index](doc/README.md)
- [Functional test guide](test/functional/README.md) and [unit test guide](src/test/README.md)
- [Contributing](CONTRIBUTING.md) and [security reporting](SECURITY.md)
- [Established FACTOR chain documentation](https://github.com/ProjectFactor/FACTOR/blob/main/doc/README.md) for the existing rules

Bitcoin Core's engineering and MIT-licensed code remain credited in the
source and [license](COPYING). Its inherited manuals are useful references,
but Bitcoin network parameters, rewards, downloads, support channels, and
release process do not describe FACTOR.

[FACTOR releases]: https://github.com/ProjectFactor/FACTOR/releases
[official website]: https://projectfactor.io/
