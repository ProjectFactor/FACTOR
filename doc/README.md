# FACTOR Core documentation

This v32.1.0 release candidate integrates Bitcoin Core v32.1 infrastructure
with FACTOR's factoring proof of work, network identity, monetary rules, and
Deadpool protocol. The source is merged into `main`; Linux and Windows
packages are planned for validation. The [root README](../README.md) provides
project and build guidance. Read the [FACTOR release notes](release-notes.md) before an
upgrade; a source merge does not establish network activation.

## FACTOR references

- The [hosted agent quickstart](../README.md#use-factor-from-an-ai-agent) and [Gateway REST and MCP reference](factor-ifaas.md#hosted-gateway-rest-and-mcp) describe the separately deployed service.
- The [architecture](factor-architecture.md), [mining](factor-mining.md), and [RPC](factor-rpc.md) references describe reviewed FACTOR v22 rules and interfaces. Use current source for v32 implementation details.
- [IFaaS](factor-ifaas.md) preserves project context with dated sources. The [repository knowledge index](../llms.txt) separates hosted Gateway material from native Core.
- [Official FACTOR website](https://projectfactor.io/) provides public project knowledge.
- [GUI payment URI notes](factor-gui-payment-uris.md) describe the integration behavior under test.
- [Functional test guide](../test/functional/README.md), [contribution guide](../CONTRIBUTING.md), and [security guidance](../SECURITY.md) apply to this tree.

## Build, data, and release guides

- [Dependencies](dependencies.md), [Unix build](build-unix.md), and [Linux installation](INSTALL_linux.md)
- [Windows build and installation status](build-windows.md)
- [FreeBSD](build-freebsd.md), [OpenBSD](build-openbsd.md), and [NetBSD](build-netbsd.md) build status
- [Configuration](bitcoin-conf.md) and [data paths](files.md)
- [FACTOR manpages](man/README.md)

The [website knowledge center](https://projectfactor.io/knowledge) and
[technical documentation](https://projectfactor.io/docs) provide public
counterparts to these engineering guides. Start with [installation](../INSTALL.md),
[node configuration](bitcoin-conf.md), [wallet files and backups](files.md),
or [native RPC](factor-rpc.md) for operator tasks.

## Inherited engineering manuals

The [developer notes](developer-notes.md), [RPC interface](JSON-RPC-interface.md),
and [fuzzing guide](fuzzing.md) retain upstream Bitcoin Core v32.1 material.
Use them as engineering references and check each instruction against this
tree. Their Bitcoin network values, executable names, and support links are
not FACTOR instructions. FACTOR's versioned source, deployment rules, and
validated chain data govern this port.

FACTOR and Bitcoin Core source attribution and the MIT license are preserved
in [COPYING](../COPYING).
