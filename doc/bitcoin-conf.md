# FACTOR `factorn.conf` configuration

FACTOR's configuration filename is `factorn.conf`. It is read by `factornd`,
`factorn-qt`, and `factorn-cli`. This v32.1 integration tree is pre-release:
production node and GUI startup are guarded, and validation binaries require
an isolated disposable data root. See the [root README](../README.md#status).

The default configuration file is in the [base data directory](files.md).
`-datadir` selects another data directory; `-conf` selects another file.
Options are written one per line as `name=value`, without a leading dash.
`#` starts a comment. Command-line settings take precedence over the
configuration file. Dynamic `settings.json` can also override static
settings; it is stored in the network-specific directory and should be
changed through the node interfaces, not edited by hand.

## FACTOR networks

| Network | Selection | Configuration section | Data subdirectory | Default P2P / RPC ports |
| --- | --- | --- | --- | --- |
| Mainnet | `-chain=main` or default | `[main]` | base directory | 30030 / 8332 |
| Testnet3 | `-testnet` or `-chain=test` | `[test]` | `testnet3/` | 42069 / 18332 |
| Regtest | `-regtest` or `-chain=regtest` | `[regtest]` | `regtest/` | 18444 / 18443 |

FACTOR has no testnet4 or usable signet network. Do not copy Bitcoin
`[testnet4]` or `[signet]` settings into a FACTOR configuration.
Network-specific settings belong under one of the three sections above
or use a prefix such as `regtest.rpcport=18443`. The `[test]` section
names FACTOR testnet3; `[testnet]` is not its section name.

Keep RPC authentication private. A sample with FACTOR names is in
[share/examples/factorn.conf](../share/examples/factorn.conf). Review every
option against the selected source revision before use. The inherited
Bitcoin Core v32.1 configuration format is the parser's upstream origin,
but Bitcoin defaults and network sections are not FACTOR instructions.
