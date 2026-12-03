# Installing FACTOR Core

Use [FACTOR releases](https://github.com/ProjectFactor/FACTOR/releases) for binaries and version-specific notes. The release list checked December 2, 2026 ends at v6.0.43 and publishes x86_64 Linux tarballs plus command-line binaries. That is verified artifact availability, not a promise of compatibility with every Linux distribution or a support lifecycle. Check published checksums, target architecture and runtime libraries before use.

## Build from source

The build uses GNU Autotools and C++17. Required core libraries include Boost, libevent, **GMP** and **Crypto++**; the last two are FACTOR requirements omitted from inherited Bitcoin instructions. The pinned depends recipes provide GMP 6.3.0 and Crypto++ 8.6.0. See [dependencies](doc/dependencies.md) and [Unix build instructions](doc/build-unix.md).

For a native headless build with depends, from the repository root:

```sh
make -C depends NO_QT=1
./autogen.sh
./configure --prefix="$PWD/depends/$(./depends/config.guess)" --without-gui
make
```

Use the actual absolute host prefix produced by depends. Do not reuse that native prefix for a different cross-compile target. Wallet support is optional: SQLite supports descriptor wallets and Berkeley DB 4.8 supports legacy wallets. `--disable-wallet` removes both wallet backends; `--without-bdb` keeps descriptor wallets when SQLite is available. Qt, ZMQ, UPnP/NAT-PMP and multiprocess components have separate configuration options.

| Platform guide | Evidence and status |
| --- | --- |
| [Unix/Linux](doc/build-unix.md) | Build definitions and x86_64 Linux release artifacts inspected; no fresh build run for this review |
| [Apple Silicon](doc/build-apple-silicon.md) | Existing FACTOR M1/Ventura guide; not retested on current macOS |
| [Intel macOS](doc/build-osx.md), [Windows](doc/build-windows.md) | Inherited upstream procedures; FACTOR build and runtime validation pending |
| [FreeBSD](doc/build-freebsd.md), [OpenBSD](doc/build-openbsd.md), [NetBSD](doc/build-netbsd.md), [Android](doc/build-android.md) | Historical engineering references, not verified supported FACTOR releases |

CI configuration and scripts are not proof that every listed target currently passes; many platform tasks in `.cirrus.yml` are commented out. No build machinery or dependency changes are part of this documentation update.

## Run and configure

The daemon is `src/factornd`; tools include `src/factorn-cli`, `src/factorn-wallet`, `src/factorn-tx`, `src/factorn-util`. GUI builds name the application `factorn-qt`. A rebrand did not rename these executables in this revision.

```sh
src/factornd -daemon
src/factorn-cli getblockchaininfo
src/factorn-cli getnetworkinfo
```

Use local cookie authentication. The optional config is `factorn.conf`; see [format and paths](doc/bitcoin-conf.md). Linux defaults to `~/.factorn/`, macOS to `~/Library/Application Support/Factorn/`, Windows to `%APPDATA%\Factorn\`. Network subdirectories are `testnet3`, `signet`, `regtest`.

| Network | Selection | P2P port | RPC port |
| --- | --- | --- | --- |
| Mainnet | default | 30030 | 8332 |
| Testnet | `-testnet` | 42069 | 18332 |
| Signet | `-signet` | 38333 | 38332 |
| Regtest | `-regtest` | 18444 | 18443 |

Values come from [`chainparams.cpp`](src/chainparams.cpp) and [`chainparamsbase.cpp`](src/chainparamsbase.cpp). Ports are configurable; custom signet parameters need separate evaluation. Synchronization time and disk needs depend on chain state and configuration; inherited Bitcoin estimates are not FACTOR measurements.

See [wallet/payout setup and mining](doc/factor-mining.md), [RPC security](doc/JSON-RPC-interface.md), [backups](doc/files.md), [Tor](doc/tor.md), [I2P](doc/i2p.md) and the [official mining reference](https://projectfactor.io/docs/mining).
