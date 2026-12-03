# FACTOR dependencies and component selection

Authority: [`configure.ac`](../configure.ac), [`depends/packages/packages.mk`](../depends/packages/packages.mk) and the package recipes at the reviewed source revision `e224c5277`. See [installation](../INSTALL.md) and [Unix builds](build-unix.md).

| Dependency | FACTOR role | Evidence |
| --- | --- | --- |
| GMP | Required integer arithmetic, PoW and Deadpool | [`gmp.mk`](../depends/packages/gmp.mk) pins 6.3.0; configure checks `__gmpz_init` |
| Crypto++ | Required challenge hash construction | [`cryptopp.mk`](../depends/packages/cryptopp.mk) pins 8.6.0; configure links `cryptopp` |
| Boost and libevent | Required core utilities/networking | Depends base package set and configure checks |
| Berkeley DB 4.8 | Optional legacy wallet backend | Disable with `--without-bdb` or `--disable-wallet`; incompatible BDB changes wallet portability |
| SQLite | Optional descriptor wallet backend | Disable with `--without-sqlite` or `--disable-wallet` |
| Qt, qrencode | Optional GUI/QR | `--without-gui`; depends `NO_QT=1` |
| ZeroMQ | Optional notifications | `--with-zmq`; depends `NO_ZMQ=1` |
| miniupnpc, libnatpmp | Optional port mapping | `--without-miniupnpc`, `--without-natpmp` |
| libmultiprocess/capnp | Experimental optional multiprocess build | Depends `MULTIPROCESS=1`, configure options |

The project uses C++17 and Autotools. Consult actual configure checks for minimum versions and package recipes for pinned build inputs; a pin is not a current security assessment. The ASERT table generator uses modern Python Decimal logarithms and type syntax; do not assume the inherited Python 3.6 test minimum can run every new utility. Deadpool functional tests additionally import `sympy`.

No dependencies were upgraded and no platform was rebuilt in this review. CI scripts contain historical targets; their presence does not certify current support.

## Upstream v22 dependency reference

The table and notes below are retained from Bitcoin Core v22.0. **Its “CVEs” column and “version used” entries are historical, not a current vulnerability scan, FACTOR bill of materials or support matrix.** FACTOR adds GMP/Crypto++ and has changed some pins. Use current recipes and an independent security review for deployment decisions.

---

Dependencies
============

These are the dependencies currently used by Bitcoin Core. You can find instructions for installing them in the `build-*.md` file for your platform.

| Dependency | Version used | Minimum required | CVEs | Shared | [Bundled Qt library](https://doc.qt.io/qt-5/configure-options.html#third-party-libraries) |
| --- | --- | --- | --- | --- | --- |
| Berkeley DB | [4.8.30](https://www.oracle.com/technetwork/database/database-technologies/berkeleydb/downloads/index.html) | 4.8.x | No |  |  |
| Boost | [1.71.0](https://www.boost.org/users/download/) | [1.64.0](https://github.com/bitcoin/bitcoin/pull/22320) | No |  |  |
| Clang<sup>[ \* ](#note1)</sup> |  | [5.0+](https://releases.llvm.org/download.html) (C++17 support) |  |  |  |
| Expat | [2.2.7](https://libexpat.github.io/) |  | No | Yes |  |
| fontconfig | [2.12.1](https://www.freedesktop.org/software/fontconfig/release/) |  | No | Yes |  |
| FreeType | [2.7.1](https://download.savannah.gnu.org/releases/freetype) |  | No |  | [Yes](https://github.com/bitcoin/bitcoin/blob/master/depends/packages/qt.mk) (Android only) |
| GCC |  | [7+](https://gcc.gnu.org/) (C++17 support) |  |  |  |
| HarfBuzz-NG |  |  |  |  | [Yes](https://github.com/bitcoin/bitcoin/blob/master/depends/packages/qt.mk) |
| libevent | [2.1.12-stable](https://github.com/libevent/libevent/releases) | [2.0.21](https://github.com/bitcoin/bitcoin/pull/18676) | No |  |  |
| libnatpmp | git commit [4536032...](https://github.com/miniupnp/libnatpmp/tree/4536032ae32268a45c073a4d5e91bbab4534773a) |  | No |  |  |
| libpng |  |  |  |  | [Yes](https://github.com/bitcoin/bitcoin/blob/master/depends/packages/qt.mk) |
| librsvg | |  |  |  |  |
| MiniUPnPc | [2.2.2](https://miniupnp.tuxfamily.org/files) |  | No |  |  |
| PCRE |  |  |  |  | [Yes](https://github.com/bitcoin/bitcoin/blob/master/depends/packages/qt.mk) |
| Python (tests) |  | [3.6](https://www.python.org/downloads) |  |  |  |
| qrencode | [3.4.4](https://fukuchi.org/works/qrencode) |  | No |  |  |
| Qt | [5.12.11](https://download.qt.io/official_releases/qt/) | [5.9.5](https://github.com/bitcoin/bitcoin/issues/20104) | No |  |  |
| SQLite | [3.32.1](https://sqlite.org/download.html) | [3.7.17](https://github.com/bitcoin/bitcoin/pull/19077) |  |  |  |
| XCB |  |  |  |  | [Yes](https://github.com/bitcoin/bitcoin/blob/master/depends/packages/qt.mk) (Linux only) |
| xkbcommon |  |  |  |  | [Yes](https://github.com/bitcoin/bitcoin/blob/master/depends/packages/qt.mk) (Linux only) |
| ZeroMQ | [4.3.1](https://github.com/zeromq/libzmq/releases) | 4.0.0 | No |  |  |
| zlib |  |  |  |  | [Yes](https://github.com/bitcoin/bitcoin/blob/master/depends/packages/qt.mk) |

<a name="note1">Note \*</a> : When compiling with `-stdlib=libc++`, the minimum supported libc++ version is 7.0.

Controlling dependencies
------------------------
Some dependencies are not needed in all configurations. The following are some factors that affect the dependency list.

#### Options passed to `./configure`
* MiniUPnPc is not needed with `--without-miniupnpc`.
* libnatpmp is not needed with `--without-natpmp`.
* Berkeley DB is not needed with `--disable-wallet` or `--without-bdb`.
* SQLite is not needed with `--disable-wallet` or `--without-sqlite`.
* Qt is not needed with `--without-gui`.
* If the qrencode dependency is absent, QR support won't be added. To force an error when that happens, pass `--with-qrencode`.
* ZeroMQ is needed only with the `--with-zmq` option.

#### Other
* librsvg is only needed if you need to run `make deploy` on (cross-compilation to) macOS.
* Not-Qt-bundled zlib is required to build the [DMG tool](../contrib/macdeploy/README.md#deterministic-macos-dmg-notes) from the libdmg-hfsplus project.
