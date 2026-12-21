# FACTOR Core documentation

This repository is the engineering reference for FACTOR, formerly FACT0RN. Start with [the project README](../README.md), [installation](../INSTALL.md) and [repository llms.txt](../llms.txt). The [official website](https://projectfactor.io/), [Knowledge Center](https://projectfactor.io/knowledge), [technical pages](https://projectfactor.io/docs) and [blog](https://projectfactor.io/blog) provide complementary public explanations.

Agent and developer entry points: [hosted quickstart](https://projectfactor.io/agent-integration) · [agent instructions](https://projectfactor.io/skill.md) · [live capabilities](https://projectfactor.io/api/v1/capabilities) · [OpenAPI schema](https://projectfactor.io/api/v1/openapi.json) · [Streamable HTTP MCP server](https://projectfactor.io/mcp) · [native node RPC reference](factor-rpc.md). The [README walkthrough](../README.md#use-factor-from-an-ai-agent) starts with a public bounty query; native RPC requires your own authenticated node.

The live hosted MCP server is [listed on Glama](https://glama.ai/mcp/connectors/io.projectfactor/integer-factorization-as-a-service). The [Gateway REST and MCP reference](factor-ifaas.md#hosted-gateway-rest-and-mcp) covers its 12 operations and December 6, 2026 contract, verified against live discovery and public reads. Hosted service contracts are reviewed separately from Core consensus.

## FACTOR technical references

The following guides describe source revision `e224c5277` (version fields 6.0.43), reviewed December 2, 2026. They link to implementation and existing tests; they do not assert live activation without chain evidence.

| Engineering guide | Website knowledge |
| --- | --- |
| [Architecture](factor-architecture.md) | [Architecture](https://projectfactor.io/knowledge/identity.md) |
| [Mathematical consensus](factor-consensus.md) | [Mathematical consensus](https://projectfactor.io/knowledge/consensus.md) |
| [Difficulty adjustment](factor-difficulty.md) | [Difficulty adjustment](https://projectfactor.io/knowledge/consensus.md) |
| [Monetary policy](factor-monetary-policy.md) | [Monetary policy](https://projectfactor.io/knowledge/monetary-policy.md) |
| [IFaaS marketplace](factor-ifaas.md) | [IFaaS marketplace](https://projectfactor.io/knowledge/ifaas.md) |
| [Deadpool protocol](factor-deadpool.md) | [Deadpool protocol](https://projectfactor.io/knowledge/deadpool.md) |
| [Mining](factor-mining.md) | [Mining](https://projectfactor.io/knowledge/mining.md) |
| [RPC reference](factor-rpc.md) | [RPC reference](https://projectfactor.io/knowledge/developer-reference.md) |
| [Scientific research](factor-research.md) | [Scientific research](https://projectfactor.io/knowledge/scientific-research.md) |
| [Benchmark provenance](factor-benchmarks.md) | [Benchmark provenance](https://projectfactor.io/knowledge/gpu-research.md) |
| [History and provenance](factor-history.md) | [History and provenance](https://projectfactor.io/knowledge/history.md) |

## Operating and integrating

- [Installation and platform status](../INSTALL.md), [Unix builds](build-unix.md), [dependencies](dependencies.md).
- [Node configuration](bitcoin-conf.md), [data files and wallet backups](files.md), [wallet and payout setup](factor-mining.md#wallet-and-payout-setup).
- [JSON-RPC and authentication](JSON-RPC-interface.md), [FACTOR RPC methods](factor-rpc.md), [REST](REST-interface.md).
- [Tor](tor.md), [I2P](i2p.md), [service startup](init.md), [DNS seed context](dnsseed-policy.md).
- [Security reporting](../SECURITY.md), [contributing](../CONTRIBUTING.md), [developer notes](developer-notes.md), [agent instructions](../AGENTS.md).
- [Functional tests](../test/functional/README.md), [unit test context](../src/test/README.md), [fuzzing](fuzzing.md), [benchmarking](benchmarking.md).
- [FACTOR release index](release-notes.md), [changelog](../CHANGELOG.md), [release preparation](release-process.md).

## Inherited engineering references

FACTOR descends from Bitcoin Core v22.0. The following references preserve useful upstream material. Upstream executable names, platform results, activation dates, governance and service configuration are not automatically FACTOR instructions. Confirm against this checkout and the FACTOR guides above; upstream release notes remain historical archives.

[Platform status](../INSTALL.md#build-from-source) covers [Intel macOS](build-osx.md), [Apple Silicon](build-apple-silicon.md), [Windows](build-windows.md), [FreeBSD](build-freebsd.md), [OpenBSD](build-openbsd.md), [NetBSD](build-netbsd.md) and [Android](build-android.md).

Other retained references: [BIP lineage](bips.md), [PSBT](psbt.md), [descriptors](descriptors.md), [external signers](external-signer.md), [ZMQ](zmq.md), [shared libraries](shared-libraries.md), [memory](reduce-memory.md), [traffic](reduce-traffic.md), [productivity](productivity.md), [translations](translation_process.md), [assets attribution](assets-attribution.md). Bitcoin-specific examples need interpretation, not mechanical renaming.

Distributed under the [MIT license](../COPYING), preserving upstream notices.
