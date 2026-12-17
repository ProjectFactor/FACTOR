# FACTOR security guidance

FACTOR security scope includes consensus, factoring proof verification,
monetary rules, Deadpool commitments and claims, networking, RPC, wallets,
and key handling. Bitcoin Core's security contacts, encryption keys, and
support lifecycle do not apply to FACTOR.

## Private disclosure

On December 2, 2026, this repository's GitHub private vulnerability
reporting endpoint returned `enabled: false`. Check the [FACTOR security
page](https://github.com/ProjectFactor/FACTOR/security) for its current status
and the [advisories](https://github.com/ProjectFactor/FACTOR/security/advisories)
for published notices. Neither link by itself confirms that private reporting
is available.

No dedicated confidential FACTOR security address, approved encryption key,
or response-time commitment has been verified. Until a private channel is
confirmed, use the [official website](https://projectfactor.io/) to request
a confidential reporting route **without sending vulnerability details**.
Do not publish exploits, private keys, wallet files, RPC credentials, or
sensitive logs in public issues, discussions, or chat.

Once a private route is verified, provide the affected revision and network,
impact, prerequisites, a minimal reproduction, and a proposed mitigation.
Coordinate disclosure with the maintainers.

## Versions and operational precautions

[FACTOR releases](https://github.com/ProjectFactor/FACTOR/releases) identify
published software, but do not establish a supported-version matrix. Read
the applicable release notes and consensus requirements before choosing a
version. This v32.1 integration tree is pre-release: production startup is
guarded, and validation binaries require isolated disposable data.

The planned support policy ends critical security fixes for v22 on the actual
v32 release date. No v32 release date has been set; the policy does not mean
that v22 support has already ended.

Protect wallet backups and credentials. Keep authenticated RPC off the
public Internet. See the [official developer reference](https://projectfactor.io/knowledge/developer-reference.md)
for FACTOR integration context.
