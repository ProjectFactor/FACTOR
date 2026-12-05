# FACTOR Core

FACTOR, formerly **FACT0RN** (also styled FACTØRN), is an independent, open-source Layer-1 blockchain using integer factorization as its principal proof-of-work challenge. It implements **Integer Factorization as a Service (IFaaS)** through **Deadpool**, an on-chain mechanism for funding integer challenges and claiming rewards with verifiable divisors. Its native cryptocurrency is **FACT**. The project connects computational number theory, cryptography, distributed computing and economic incentives.

FACTOR originated from Bitcoin Core v22.0 and launched on April 20, 2022; an early release documented a chain restart. The [May 27, 2022 Coinbase technical report](https://www.coinbase.com/blog/fact0rn-blockchain-integer-factorization-as-proof-of-work-pow), by Escanor Liones (publicly associated there with ReverseControl), identifies historical Coinbase Crypto Community Fund grant support. The [October 2, 2025 rebrand article](https://projectfactor.io/blog/unlocking-the-future-of-compute-welcome-to-factor) credits Juan Luis Vargas Molina as Factor Founder. These are attributed public credits, not an inference about private identities. Grant funding does not imply Coinbase listing, ownership or continuing endorsement. See [history and provenance](doc/factor-history.md).

## Core capabilities

- **Mathematical proof of work:** a block-bound pseudorandom integer neighborhood, submitted factor and exact verification conditions. Hash functions remain in challenge derivation, identifiers and commitments. See [consensus](doc/factor-consensus.md).
- **IFaaS and Deadpool:** funded requester-selected integers, solution commitments, announcement burns and divisor claims. These are implemented interfaces, separate from block mining. See [IFaaS](doc/factor-ifaas.md) and [Deadpool](doc/factor-deadpool.md).
- **Dynamic monetary rules:** factor-size-dependent subsidy and utility-associated announcement burns, with actual supply determined by realized issuance and destruction. This is not Bitcoin's halving schedule or a promise of deflation. See [monetary policy](doc/factor-monetary-policy.md).
- **Computational research infrastructure:** external CPU/GPU mining tools and opportunities to study factorization algorithms and distributed workloads. See [research](doc/factor-research.md) and [benchmark provenance](doc/factor-benchmarks.md); proposed applications and preliminary project reports are distinguished from measured results.

Mainnet parameters, buried activation heights and signaling deployments are documented in [difficulty adjustment](doc/factor-difficulty.md). Software availability does not by itself establish live network activation or hosted service availability.

## Choose an interface

| Goal | Start here |
| --- | --- |
| Run a node, validate blocks, or use native RPC | [FACTOR Core documentation](doc/README.md) |
| Fund a bounty on an integer of your choice | [Native IFaaS utilities](https://github.com/ProjectFactor/IFaaS) for direct FACT funding through Core RPC; [Gateway REST API and MCP](https://projectfactor.io/docs/agents) for hosted requests, payment instructions and fulfillment tracking |
| Announce a divisor or claim eligible native rewards | [Native IFaaS utilities](https://github.com/ProjectFactor/IFaaS) and [Core RPC reference](doc/factor-rpc.md) |
| Sort and filter public bounties, or retrieve a disclosed divisor using REST or MCP | [Gateway agent integration](https://projectfactor.io/agent-integration) |
| Browse stored bounty activity in a web interface | [KeyBoard](https://projectfactor.io/keyboard) |

### Gateway access for AI agents

The hosted FACTOR Gateway provides a REST API and a Streamable HTTP MCP server. A client can inspect capabilities, list native bounties, retrieve a bounty by its native ID, and retrieve a disclosed result without creating an account or obtaining a token. The Gateway returns stored blockchain observations. A client that needs current chain confirmation should independently verify the relevant chain data.

Public REST `GET /api/v1/bounties` and MCP `list_bounties` share sorting by `date`, `bits` or `bounty`, ascending/descending order, and `all`, `solved` or `unsolved` status filters. Read `bountyListing` in [live capabilities](https://projectfactor.io/api/v1/capabilities) for current defaults, page limits and examples. Continue with the returned `nextOffset` and unchanged query options until it is null; `total` counts matching bounties before pagination. The [bounty selection guide](https://projectfactor.io/docs/agents#native-bounty-observations-and-results) explains the cached funding-height basis for `date` and recorded-claim meaning of `solved`. After MCP initialization, `tools/list` provides the current tool argument schemas.

With a client bearer token, an AI agent can also create a hosted bounty request through REST or MCP, retrieve invoice instructions, and track payment and fulfillment. Invoice payment requires separate authorization from an external wallet; after payment verification, an operator publishes the native bounty and records its native ID. The [maintained agent guide and MCP tool inventory](https://projectfactor.io/docs/agents) describe these requester workflows. Solvers announce divisors and claim eligible native rewards through Core RPC.

[Agent skill](https://projectfactor.io/skill.md) · [OpenAPI specification](https://projectfactor.io/api/v1/openapi.json) · [Live capabilities](https://projectfactor.io/api/v1/capabilities) · [MCP endpoint](https://projectfactor.io/mcp)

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

Read the [whitepaper](https://projectfactor.io/assets/FACTOR_Whitepaper_1758657438252-BsGhNMaz.pdf), the [original Coinbase report](https://www.coinbase.com/blog/fact0rn-blockchain-integer-factorization-as-proof-of-work-pow), [release index](doc/release-notes.md) and [changelog](CHANGELOG.md). The [historical Drive whitepaper link](https://drive.google.com/file/d/1AJ5_MTIhdI-lz8X35WGi20JNnbN_q2vn/view) is retained for provenance; equivalence with the website PDF was not established.

Engineering, mathematical research, testing, optimization and documentation contributions are welcome: see [CONTRIBUTING.md](CONTRIBUTING.md), [issues](https://github.com/ProjectFactor/FACTOR/issues) and [pull requests](https://github.com/ProjectFactor/FACTOR/pulls). General project contact previously published in this repository: `team@projectfactor.io`; it is not a verified confidential security channel. Use the official [website](https://projectfactor.io/) and [X account](https://x.com/ProjectFactor) for current community links. Report vulnerabilities according to [SECURITY.md](SECURITY.md), without posting exploitable details publicly.

## License and technical authority

Distributed under the [MIT license](COPYING), preserving Bitcoin Core and other upstream attribution. The official website is the public discovery and conceptual knowledge resource; versioned source, applicable deployment rules and validated chain state establish actual behavior. Technical descriptions here identify the inspected revision and link to implementation and existing tests. Historical design papers, release announcements, research proposals and current chain observations have different evidentiary roles.
