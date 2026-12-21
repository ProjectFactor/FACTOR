# FACTOR Core

FACTOR, formerly **FACT0RN** (also styled FACTØRN), is an independent, open-source Layer-1 blockchain using integer factorization as its principal proof-of-work challenge. It implements **Integer Factorization as a Service (IFaaS)** through **Deadpool**, an on-chain mechanism for funding integer challenges and claiming rewards with verifiable divisors. Its native cryptocurrency is **FACT**. The project connects computational number theory, cryptography, distributed computing and economic incentives.

## Use FACTOR from an AI agent

[![FACTOR — Integer Factorization as a Service MCP connector – tool definition quality and endpoint health on Glama](https://glama.ai/mcp/connectors/io.projectfactor/integer-factorization-as-a-service/badges/score.svg)](https://glama.ai/mcp/connectors/io.projectfactor/integer-factorization-as-a-service)

The hosted MCP server is live and [listed on Glama](https://glama.ai/mcp/connectors/io.projectfactor/integer-factorization-as-a-service). Its December 6, 2026 contract exposes 12 tools for public bounty discovery, client credentials, requests, payment submission and publication tracking. See the [hosted integration reference](doc/factor-ifaas.md#hosted-gateway-rest-and-mcp) for the operation directory.

**Which open bounty offers the largest FACT reward?**

- **Hosted MCP:** [https://projectfactor.io/mcp](https://projectfactor.io/mcp), using Streamable HTTP.
- **Hosted REST:** [Live capabilities](https://projectfactor.io/api/v1/capabilities) and [OpenAPI schema](https://projectfactor.io/api/v1/openapi.json).
- **Native node RPC:** the [release-specific RPC reference](doc/factor-rpc.md) for your own authenticated FACTOR node. See [Getting started](#getting-started) to build and run a node.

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

## Core capabilities

- **Mathematical proof of work:** a block-bound pseudorandom integer neighborhood, submitted factor and exact verification conditions. Hash functions remain in challenge derivation, identifiers and commitments. See [consensus](doc/factor-consensus.md).
- **IFaaS and Deadpool:** funded requester-selected integers, solution commitments, announcement burns and divisor claims. These are implemented interfaces, separate from block mining. See [IFaaS](doc/factor-ifaas.md) and [Deadpool](doc/factor-deadpool.md).
- **Dynamic monetary rules:** factor-size-dependent subsidy and utility-associated announcement burns, with actual supply determined by realized issuance and destruction. This is not Bitcoin's halving schedule or a promise of deflation. See [monetary policy](doc/factor-monetary-policy.md).
- **Computational research infrastructure:** external CPU/GPU mining tools and opportunities to study factorization algorithms and distributed workloads. See [research](doc/factor-research.md) and [benchmark provenance](doc/factor-benchmarks.md); proposed applications and preliminary project reports are distinguished from measured results.

Mainnet parameters, buried activation heights and signaling deployments are documented in [difficulty adjustment](doc/factor-difficulty.md). Software availability does not by itself establish live network activation or hosted service availability.

## Ecosystem

| Component | Role | Official page |
| --- | --- | --- |
| Factor | Blockchain, validation and FACT settlement | [FACTOR](https://projectfactor.io/) |
| Gateway (formerly Rhitta) | Hosted bounty intake, public REST and MCP discovery, client-scoped requests, and fulfillment tracking. | [Gateway](https://projectfactor.io/gateway) |
| KeyBoard | Bounty and activity dashboard | [KeyBoard](https://projectfactor.io/keyboard) |
| Factory | Branded mining/computational infrastructure | [Factory](https://projectfactor.io/factory) |

Deadpool is the protocol mechanism; KeyBoard presents its activity. Independent miners and full nodes do not depend on a single hosted pool. See [architecture](doc/factor-architecture.md) and [website ecosystem knowledge](https://projectfactor.io/knowledge/ecosystem.md).

## Official knowledge and engineering documentation

[Website](https://projectfactor.io/) · [Knowledge Center](https://projectfactor.io/knowledge) · [Technical reference](https://projectfactor.io/docs) · [Blog](https://projectfactor.io/blog) · [Website llms.txt](https://projectfactor.io/llms.txt) · [Full website knowledge](https://projectfactor.io/llms-full.txt) · [Explorer](https://explorer.projectfactor.io/) · [Official X](https://x.com/ProjectFactor)

Start with the [repository documentation index](doc/README.md), [repository llms.txt](llms.txt) and [agent guidance](AGENTS.md).

| Engineering reference | Website counterpart |
| --- | --- |
| [Architecture](doc/factor-architecture.md) | [Identity](https://projectfactor.io/knowledge/identity.md) |
| [Consensus](doc/factor-consensus.md), [difficulty](doc/factor-difficulty.md) | [Consensus reference](https://projectfactor.io/docs/consensus) |
| [Monetary policy](doc/factor-monetary-policy.md) | [Monetary reference](https://projectfactor.io/docs/monetary-policy) |
| [IFaaS](doc/factor-ifaas.md), [Deadpool](doc/factor-deadpool.md) | [IFaaS reference](https://projectfactor.io/docs/ifaas) |
| [Mining](doc/factor-mining.md) | [Mining reference](https://projectfactor.io/docs/mining) |
| [RPC](doc/factor-rpc.md) | [Developer reference](https://projectfactor.io/docs/rpc) |
| [Research](doc/factor-research.md), [benchmarks](doc/factor-benchmarks.md) | [Scientific research](https://projectfactor.io/knowledge/scientific-research.md) |
| [History](doc/factor-history.md), [changelog](CHANGELOG.md) | [Project history](https://projectfactor.io/knowledge/history.md) |

## Getting started

Download appropriate artifacts from [FACTOR releases](https://github.com/ProjectFactor/FACTOR/releases), read the release notes and verify published checksums. The latest published release verified on December 2, 2026 was **v6.0.43**; this source checkout includes later changes. Published assets inspected are x86_64 Linux binaries; other platform guides have separate validation caveats. Binary names remain `factornd`, `factorn-cli`, `factorn-wallet`, `factorn-tx` and `factorn-util` at this revision.

For a native headless source build, after installing the prerequisites in [INSTALL.md](INSTALL.md) and [Unix build notes](doc/build-unix.md):

```sh
make -C depends NO_QT=1
./autogen.sh
./configure --prefix="$PWD/depends/$(./depends/config.guess)" --without-gui
make
```

The prefix must match the host directory actually produced by depends; cross-compilation needs an explicit target. These commands were checked against build definitions, not executed during the documentation review.

Run the daemon and inspect its state using same-user cookie authentication:

```sh
src/factornd -daemon
src/factorn-cli getblockchaininfo
src/factorn-cli getnetworkinfo
```

On Linux the default directory is `~/.factorn/` and the optional configuration file is `factorn.conf`. Mainnet defaults are P2P **30030**, RPC **8332**; testnet is selected with `-testnet` and uses RPC **18332**. See [configuration](doc/bitcoin-conf.md), [data and wallet files](doc/files.md), [RPC security](doc/JSON-RPC-interface.md), [Tor](doc/tor.md) and [I2P](doc/i2p.md). Installing Tor alone does not guarantee a Tor-only node; configure and verify the intended connections.

### Create a wallet and mining payout address

With a wallet-enabled node running, execute these commands from the repository root to create and load a descriptor wallet named `mining`, enable loading it on future starts, and generate a receiving address:

```sh
src/factorn-cli -named createwallet wallet_name=mining descriptors=true load_on_startup=true
src/factorn-cli -rpcwallet=mining getnewaddress
```

Replace `<address returned above>` with the address from `getnewaddress`:

```sh
src/factorn-cli -rpcwallet=mining getaddressinfo '<address returned above>'
```

For miners that request a payout script, copy the `scriptPubKey` field from the result. Mining rewards paid to that script belong to this wallet; the miner does not need its private keys. If you already have a wallet that is not loaded, use `src/factorn-cli loadwallet mining` instead of creating it again.

Back up the wallet to a secure location using an absolute destination path on the node's machine:

```sh
src/factorn-cli -rpcwallet=mining backupwallet '/absolute/path/to/mining-wallet-backup.dat'
```

See [wallet files and backups](doc/files.md) and the [mining walkthrough](doc/factor-mining.md) for more detail, including the offline `factorn-wallet` alternative. The current [factoring miner repository](https://github.com/ProjectFactor/factoring) documents Docker/YAFU; inspect its revision-specific setup. Keep RPC private and use [rpcauth](share/rpcauth/README.md) when static integration credentials are required.

## Coin distribution

The repository's launch documentation states there was no presale, premine, preallocation or predistribution. This is a historical distribution claim, not a present ownership audit. FACT can be mined, transferred and acquired from available markets; consult the [official acquisition page](https://projectfactor.io/buy-factor) for current information rather than historical exchange lists. Native FACT is not inherently an ERC-20 token.

## Related repositories

| Repository | Role and reviewed status |
| --- | --- |
| [FACTOR Core](https://github.com/ProjectFactor/FACTOR) | Consensus, node, wallet and RPC implementation |
| [IFaaS](https://github.com/ProjectFactor/IFaaS) | Native bounty utilities through Core RPC; review the documented script limitations and Core's claim rules |
| [factoring](https://github.com/ProjectFactor/factoring) | CPU/container miner and solver integration; legacy branding remains |
| [GPUDispersion](https://github.com/ProjectFactor/GPUDispersion) | GPU candidate-screening research; reported counts lack full benchmark provenance |
| [FactWallet](https://github.com/ProjectFactor/FactWallet) | Lightweight wallet based on Electrum; do not mistake inherited Electrum instructions for verified FACTOR setup |
| [FactWalletServer](https://github.com/ProjectFactor/FactWalletServer) | ElectrumX-derived server; [README.rst](https://github.com/ProjectFactor/FactWalletServer/blob/master/README.rst) verified, operational status not tested |

## Research, releases and contributing

FACTOR originated from Bitcoin Core v22.0 and launched on April 20, 2022; an early release documented a chain restart. The [May 27, 2022 Coinbase technical report](https://www.coinbase.com/blog/fact0rn-blockchain-integer-factorization-as-proof-of-work-pow), by Escanor Liones (publicly associated there with ReverseControl), identifies historical Coinbase Crypto Community Fund grant support. The [October 2, 2025 rebrand article](https://projectfactor.io/blog/unlocking-the-future-of-compute-welcome-to-factor) credits Juan Luis Vargas Molina as Factor Founder. These are attributed public credits, not an inference about private identities. Grant funding does not imply Coinbase listing, ownership or continuing endorsement. See [history and provenance](doc/factor-history.md).

Read the [whitepaper](https://projectfactor.io/assets/FACTOR_Whitepaper_1758657438252-BsGhNMaz.pdf), the [original Coinbase report](https://www.coinbase.com/blog/fact0rn-blockchain-integer-factorization-as-proof-of-work-pow), [release index](doc/release-notes.md) and [changelog](CHANGELOG.md). The [historical Drive whitepaper link](https://drive.google.com/file/d/1AJ5_MTIhdI-lz8X35WGi20JNnbN_q2vn/view) is retained for provenance; equivalence with the website PDF was not established.

Engineering, mathematical research, testing, optimization and documentation contributions are welcome: see [CONTRIBUTING.md](CONTRIBUTING.md), [issues](https://github.com/ProjectFactor/FACTOR/issues) and [pull requests](https://github.com/ProjectFactor/FACTOR/pulls). General project contact previously published in this repository: `team@projectfactor.io`; it is not a verified confidential security channel. Use the official [website](https://projectfactor.io/) and [X account](https://x.com/ProjectFactor) for current community links. Report vulnerabilities according to [SECURITY.md](SECURITY.md), without posting exploitable details publicly.

## License and technical authority

Distributed under the [MIT license](COPYING), preserving Bitcoin Core and other upstream attribution. The official website is the public discovery and conceptual knowledge resource; versioned source, applicable deployment rules and validated chain state establish actual behavior. Technical descriptions here identify the inspected revision and link to implementation and existing tests. Historical design papers, release announcements, research proposals and current chain observations have different evidentiary roles.
