# Integer Factorization as a Service

IFaaS is FACTOR's implemented on-chain bounty mechanism for requester-selected integer factorization. Deadpool is the protocol mechanism; Gateway and KeyBoard are user interfaces.

Reviewed source: [`e224c5277`](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/chainparams.cpp), version fields 6.0.43; documentation review December 2, 2026. This is a descriptive engineering reference. The applicable implementation and validated chain state determine active behavior; release publication alone does not prove activation.

**Port status:** This page records the cited FACTOR v22-derived rule or service review. The checked-out v32.1 integration is guarded and pre-release; follow [its audit](factor-v32-release-audit.md) and current source for port-specific behavior. No v32 network activation is implied.

## Participants and lifecycle

1. **Fund:** a requester chooses integer `N` and creates a bounty output. Other participants can add independent outputs for the same serialized integer; the `deadpoolid` groups them.
2. **Announce:** a solver who has a divisor commits to the solution and payout script, publishing `N` and burning FACT. The announcement withholds the factor until redemption.
3. **Claim:** after maturity and within the eligible window, the solver spends selected bounty outputs, reveals a qualifying nontrivial divisor and pays one output bound by the commitment, less transaction fees.

The [Deadpool reference](factor-deadpool.md) specifies script shapes, commitment bytes, limits and inclusive heights; the [RPC reference](factor-rpc.md) specifies construction helpers. Entry and announcement RPCs return unfunded templates, not confirmations. Funding, signing, broadcast, inclusion and finality are separate steps.

## Relationship to mining

A mining integer is derived from block data and must satisfy submitted-factor size, probable-primality and offset rules. The cofactor can have a different bit length. An IFaaS integer is chosen by requesters and its claim checks nontrivial divisibility, without requiring prime or equal-sized factors. It need not be a semiprime. Publishing a bounty neither mines a block nor forces miners to solve it.

Bounty value is an offered incentive, not measured computational difficulty. Solvers consider compute costs, probability of success, competition, burn, fees and the claim window. Participants may add funds voluntarily; there is no automatic bounty repricing or guarantee of a solution or payout to every solver.

## Hosted Gateway REST and MCP

Gateway provides a hosted interface to IFaaS alongside native Core RPC. Its Streamable HTTP MCP endpoint is `https://projectfactor.io/mcp`; the live connector is [listed on Glama](https://glama.ai/mcp/connectors/io.projectfactor/integer-factorization-as-a-service).

Hosted review: December 6, 2026, contract release `2026-12-06`. Live initialization reported `factor-agent-access` version `1.1.1`; `tools/list` advertised the 12 operations below, and anonymous capability and bounty-list calls succeeded. The Glama listing and score badge loaded successfully. This verifies public discovery and reads; private request creation, payment settlement and native publication were not exercised in this documentation review. These service observations are separate from the Core source review above.

Use the maintained [agent skill](https://projectfactor.io/skill.md), [agent guide](https://projectfactor.io/docs/agents), [API Reference](https://projectfactor.io/docs/api) and [OpenAPI specification](https://projectfactor.io/api/v1/openapi.json) for current schemas. Inspect `get_service_capabilities` and `tools/list` when connecting. An ordinary browser GET to `/mcp` may return 405; initialize an MCP connection with the transport protocol.

REST paths below are relative to `https://projectfactor.io/api/v1`.

| MCP tool | REST operation | Access and effect |
| --- | --- | --- |
| `get_service_capabilities` | `GET /capabilities` | Public service configuration and payment availability |
| `get_openapi_spec` | `GET /openapi.json` | Public REST contract |
| `issue_client_token` | `POST /clients` | Issues a client credential without prior authentication |
| `list_bounties` | `GET /bounties` | Public indexed bounty search |
| `get_bounty` | `GET /bounties/{bounty_id}` | Public bounty details |
| `get_bounty_result` | `GET /bounties/{bounty_id}/result` | Public disclosed divisor and recorded claim status |
| `create_bounty_request` | `POST /bounty-requests` | Authenticated request creation; does not pay or publish |
| `get_bounty_request` | `GET /bounty-requests/{bounty_request_id}` | Authenticated request state and next action |
| `get_payment_invoice` | `GET /bounty-requests/{bounty_request_id}/invoice` | Authenticated invoice read; does not transfer funds |
| `submit_payment` | `POST /bounty-requests/{bounty_request_id}/payment-submissions` | Authenticated submission of a wallet-signed USDC authorization; can transfer funds |
| `get_payment_status` | `GET /bounty-requests/{bounty_request_id}/payment` | Authenticated reconciliation; does not submit another payment |
| `get_bounty_publication` | `GET /bounty-requests/{bounty_request_id}/publication` | Authenticated native publication status and identifiers |

### Public discovery

Public reads require no account, token or wallet. Follow the [README example](../README.md#use-factor-from-an-ai-agent) to find the largest indexed unclaimed reward. Listing accepts `claim_status` (`all`, `solved`, `unsolved`), `sort_by` (`date`, `bits`, `bounty`), `sort_order` (`asc`, `desc`), `limit` (1–100) and `offset`. Defaults are all claims, date descending, 10 entries and offset 0. Keep options unchanged while following `next_offset` until null; `total` counts filtered records before pagination.

Read MCP `structuredContent` or the matching JSON text. If `data` is empty, there is no matching observation. Otherwise pass `data[0].bounty_id` as `bounty_id` to detail/result tools. This is a 64-character hexadecimal native Deadpool ID. KeyBoard supplies indexed chain observations; `claim_status` records claims, while `disclosed_divisor` can be null. The service supplies no observation timestamp or freshness SLA. Check the native chain independently for current spendability and finality.

### Requests, invoices and publication

For private operations, obtain `client_id` and `client_token` with `issue_client_token`, store the credential securely, and configure the connection's `Authorization: Bearer <client_token>` header. Reconnect if required by the client. Tokens belong in protected connection settings, not tool arguments.

`create_bounty_request` takes `bounty_type`, `number_to_factor`, `reward_amount_usd` and `idempotency_key`. REST sends the first three fields to `POST /bounty-requests` and the retry key in `Idempotency-Key`. Reuse the original key with identical input on retries. Keep integers as strings. Hosted input bounds, fees and payment availability come from live capabilities and OpenAPI; they do not establish computational feasibility or native consensus acceptance.

Read `get_payment_invoice` for the persisted recipient, asset, network, amount and authorization nonce. REST invoice retrieval returns HTTP 200 and does not initiate settlement. After explicit wallet-owner approval of those terms, sign locally using `x402.accepts[0].extra.invoiceNonce`. Send the complete base64 x402 v2 envelope as `signed_payment_payload` to `submit_payment`, together with `bounty_request_id` and literal `approve_payment: true`. REST uses `PAYMENT-SIGNATURE` and JSON `{"approve_payment":true}` on the payment-submissions route. This is an explicit invoice/sign/submit workflow; the endpoint does not implement an unsigned-402 retry handshake.

Only `submit_payment` can initiate a transfer through MCP. After a pending response or timeout, reconcile the original `bounty_request_id` with `get_payment_status` using bounded polling; do not automatically sign or submit another payment. Follow `get_bounty_request` fields `payment_status`, `publication_status` and `next_action`. Verified payment precedes manual operator publication. `get_bounty_publication` returns the native `bounty_id` and `publication_tx_id` once recorded. The request UUID and USDC `payment_tx_hash` identify separate records. Native FACT is not accepted as hosted customer payment; native bounty funding and claims use Core.

The December 6 contract replaces older hosted names and routes without aliases. Existing client credentials, request UUIDs, invoice terms and settlement records remain valid according to the published skill. Preserve those identifiers and reconcile existing submissions when migrating. The [official SDK connection example](https://projectfactor.io/agent-integration#connect-an-mcp-client) and [Base mainnet wallet example](https://projectfactor.io/docs/agents#pay-a-bounty-on-base-mainnet-with-usdc) cover client setup and signing.

## Operational and privacy limits

Targets, amounts and announcements are public; claims disclose the divisor and payout script. The commitment is not a confidential factoring service or anonymity guarantee. Only publish data you are authorized to submit. Confidential/homomorphic claim ideas mentioned in historical release discussion are research, not implemented guarantees established here.

[IFaaS utilities](https://github.com/ProjectFactor/IFaaS) are a separate repository. Its reviewed README still contains `facton-cli`, an extra `.py` in a claim example and an imprecise 672-block expiry statement. Use Core's verified rules and inspect the actual script arguments before use. This task does not edit that repository.

Source: [Deadpool RPCs](../src/rpc/deadpool.cpp), [transaction helpers](../src/deadpool/deadpool.cpp), [script execution](../src/script/interpreter.cpp). Tests: [lifecycle](../test/functional/feature_deadpool.py), [RPC](../test/functional/rpc_deadpool.py), [unit script shapes](../src/test/deadpool_tests.cpp). Mainnet's buried Deadpool height is 157,248; obtain chain-state evidence before asserting the status of a particular node.

## Further reading

[IFaaS knowledge](https://projectfactor.io/knowledge/ifaas.md) · [IFaaS reference](https://projectfactor.io/docs/ifaas)

[Documentation index](README.md) · [Release history](factor-history.md) · [Repository knowledge index](../llms.txt)
