# FACTOR data and installed files

FACTOR uses its own data paths and configuration filename. This v32.1 tree is
a pre-release port: production node, wallet tool, and GUI startup are guarded.
Use validation binaries only with disposable data under
`FACTOR_VALIDATION_ROOT`; do not point them at a live node's data.

## Default data directory

| Platform | FACTOR base directory |
| --- | --- |
| Linux and other Unix-like systems | `$HOME/.factorn/` |
| macOS | `$HOME/Library/Application Support/Factorn/` |
| Windows | `%APPDATA%\Factorn\` |

`-datadir=<path>` overrides the base directory. Mainnet uses that directory
directly. FACTOR testnet3 uses `testnet3/` beneath it; regtest uses
`regtest/`. FACTOR has no testnet4 or usable signet chain. The static
`factorn.conf` file is in the base directory by default; dynamic
`settings.json`, the RPC cookie, and chain data are network-specific.
See [configuration](bitcoin-conf.md) for sections and default ports.

## Chain data

| Path under the network directory | Role |
| --- | --- |
| `blocks/blkNNNNN.dat`, `blocks/revNNNNN.dat` | Serialized FACTOR blocks and undo data |
| `blocks/index/` | Block index |
| `chainstate/` | UTXO state |
| `announcedb/` | Deadpool announcement validation state; preserve with chain data |
| `indexes/deadpool/` | Optional Deadpool discovery index, distinct from `announcedb/` |
| `indexes/txindex/`, `indexes/blockfilter/` | Optional indexes when enabled |
| `wallets/` | Wallet databases and metadata |
| `peers.dat`, `banlist.json`, `anchors.dat` | Peer and ban state |
| `mempool.dat`, `fees/` | Mempool and fee estimate state |
| `debug.log`, `factornd.pid`, `.cookie`, `.lock` | Logs, process ID, RPC cookie, and data lock |

The block files and `announcedb/` need FACTOR-specific migration and replay
validation. A newer source build is not proof that existing v22 chain or
wallet data can be opened in place. Do not remove or replace these directories
as a routine upgrade step. Back up wallets through a supported node release;
protect wallet files and RPC credentials.

## Install names

The CMake targets use FACTOR names: `factornd`, `factorn-cli`,
`factorn-qt` (when GUI is enabled), `factorn-wallet`, `factorn-tx`,
`factorn-util`, and the optional `factorn` wrapper. Build options control
which targets are present. Experimental validation binaries are not installed
as ordinary node tools. Installed manpages, when enabled, use the same
FACTOR names.

This file supersedes the inherited Bitcoin Core v32.1 path listing for this
port. Upstream source attribution remains in [COPYING](../COPYING).
