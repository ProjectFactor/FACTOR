# Native Windows MSVC build status

This v32.1 FACTOR port has **no validated native Windows release build**.
A successful compile alone does not establish FACTOR chain or wallet
compatibility on this platform.

The repository has `vs2026` and `vs2026-static` configure presets in
[CMakePresets.json](../CMakePresets.json), using the vcpkg toolchain.
[vcpkg.json](../vcpkg.json) pins GMP 6.3.0 and Crypto++ 8.6.0; both are
required in all FACTOR builds. The presets also enable GUI and ZMQ, so their
dependencies and runtime packaging need separate validation.

Before publishing native Windows artifacts, build with the intended MSVC
toolchain, run the unit and relevant functional suites, inspect linked
libraries and install contents, verify `%APPDATA%\Factorn` and
`factorn.conf` defaults, and test historical chain/wallet migration on
disposable copies. Record exact toolchain and test results in the release
notes. See [dependencies](dependencies.md) and [data paths](files.md).

Bitcoin Core's Visual Studio guide is upstream engineering provenance; its
Bitcoin repository URL, paths, support claims, and binaries do not describe
this FACTOR tree.
