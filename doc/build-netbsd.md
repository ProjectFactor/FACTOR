# FACTOR applicability: NetBSD

The guide below preserves historical Bitcoin Core platform procedures and upstream attribution. It is **not a verified current FACTOR support claim**. This review inspected build definitions and published x86_64 Linux artifacts but did not build or run this target. Old OS/SDK versions and upstream release claims below describe that historical context.

For FACTOR, start with [INSTALL.md](../INSTALL.md) and [dependencies](dependencies.md). Clone [ProjectFactor/FACTOR](https://github.com/ProjectFactor/FACTOR), use the actual host-specific depends/config.site output, and include GMP and Crypto++ as required by [`configure.ac`](../configure.ac). Core executables are `factornd`, `factorn-cli`, `factorn-wallet`, `factorn-tx`, `factorn-util`; GUI builds use `factorn-qt`. Names in build-system paths such as `bitcoin_config.h` may legitimately remain upstream names and must not be mechanically renamed.

Configuration remains `factorn.conf`, with platform paths in [files.md](files.md); do not reuse a Bitcoin data directory. Upstream clone/run/package commands below require adaptation and validation before use. Current FACTOR downloads are on [releases](https://github.com/ProjectFactor/FACTOR/releases); see [mining reference](https://projectfactor.io/docs/mining). Record platform/toolchain/test evidence before advertising support.

## Historical upstream procedure

NetBSD build guide
======================
(updated for NetBSD 8.0)

This guide describes how to build bitcoind and command-line utilities on NetBSD.

This guide does not contain instructions for building the GUI.

Preparation
-------------

You will need the following modules, which can be installed via pkgsrc or pkgin:

```
autoconf
automake
boost
git
gmake
libevent
libtool
pkg-config
python37

git clone https://github.com/bitcoin/bitcoin.git
```

See [dependencies.md](dependencies.md) for a complete overview.

### Building BerkeleyDB

BerkeleyDB is only necessary for the wallet functionality. To skip this, pass
`--disable-wallet` to `./configure` and skip to the next section.

It is recommended to use Berkeley DB 4.8. You cannot use the BerkeleyDB library
from ports, for the same reason as boost above (g++/libstd++ incompatibility).
If you have to build it yourself, you can use [the installation script included
in contrib/](/contrib/install_db4.sh) like so:

```bash
./contrib/install_db4.sh `pwd`
```

from the root of the repository. Then set `BDB_PREFIX` for the next section:

```bash
export BDB_PREFIX="$PWD/db4"
```

### Building Bitcoin Core

**Important**: Use `gmake` (the non-GNU `make` will exit with an error).

With wallet:
```bash
./autogen.sh
./configure --with-gui=no CPPFLAGS="-I/usr/pkg/include" \
    LDFLAGS="-L/usr/pkg/lib" \
    BOOST_CPPFLAGS="-I/usr/pkg/include" \
    BOOST_LDFLAGS="-L/usr/pkg/lib" \
    BDB_LIBS="-L${BDB_PREFIX}/lib -ldb_cxx-4.8" \
    BDB_CFLAGS="-I${BDB_PREFIX}/include" \
    MAKE=gmake
```

Without wallet:
```bash
./autogen.sh
./configure --with-gui=no --disable-wallet \
    CPPFLAGS="-I/usr/pkg/include" \
    LDFLAGS="-L/usr/pkg/lib" \
    BOOST_CPPFLAGS="-I/usr/pkg/include" \
    BOOST_LDFLAGS="-L/usr/pkg/lib" \
    MAKE=gmake
```

Build and run the tests:
```bash
gmake # use "-j N" here for N parallel jobs
gmake check
```
