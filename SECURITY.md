# FACTOR security guidance

FACTOR security scope includes consensus and chain selection, proof verification, monetary rules, Deadpool commitments and claims, networking, RPC, wallets and key handling. This repository descends from Bitcoin Core, but Bitcoin Core's contacts, keys and support lifecycle are not FACTOR disclosure channels or commitments.

## Private disclosure

On December 2, 2026 the public GitHub API endpoint for this repository's private vulnerability reporting returned `enabled: false`. See the [security page](https://github.com/ProjectFactor/FACTOR/security) for current status and [advisories](https://github.com/ProjectFactor/FACTOR/security/advisories) for any published project notices. A link to those pages does not imply that reporting is enabled or that an advisory has been issued.

No dedicated confidential FACTOR security address, approved encryption key or response-time commitment was verified during this review. The historical general project address is not evidence of such a channel. Maintainers need to enable GitHub private reporting or publish and authenticate an approved private disclosure contact.

Until a private route is confirmed, use the [official website](https://projectfactor.io/) to request a confidential reporting route **without sending vulnerability details**. Do not publish exploits, private keys, wallet files, RPC credentials or sensitive logs in issues, discussions or chat. Once a route is verified, privately provide the affected revision/network, impact, prerequisites, minimal reproduction and proposed mitigation. Coordinate disclosure with maintainers; no response SLA is promised here.

## Versions and operational precautions

[Release history](https://github.com/ProjectFactor/FACTOR/releases) identifies published software, not an approved supported-version matrix. Maintainers have not established such a matrix in the evidence reviewed; do not infer that old releases remain supported. Compare release notes and applicable consensus requirements before choosing a version.

Protect wallet backups and credentials, keep authenticated [RPC](doc/JSON-RPC-interface.md) off the public Internet, and distinguish the validation announcement database from discovery indexes when integrating [Deadpool](doc/factor-deadpool.md). For node integration context see the [official developer reference](https://projectfactor.io/knowledge/developer-reference.md).
