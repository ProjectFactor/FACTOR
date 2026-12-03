# FACTOR applicability: Android

The guide below preserves historical Bitcoin Core platform procedures and upstream attribution. It is **not a verified current FACTOR support claim**. This review inspected build definitions and published x86_64 Linux artifacts but did not build or run this target. Old OS/SDK versions and upstream release claims below describe that historical context.

For FACTOR, start with [INSTALL.md](../INSTALL.md) and [dependencies](dependencies.md). Clone [ProjectFactor/FACTOR](https://github.com/ProjectFactor/FACTOR), use the actual host-specific depends/config.site output, and include GMP and Crypto++ as required by [`configure.ac`](../configure.ac). Core executables are `factornd`, `factorn-cli`, `factorn-wallet`, `factorn-tx`, `factorn-util`; GUI builds use `factorn-qt`. Names in build-system paths such as `bitcoin_config.h` may legitimately remain upstream names and must not be mechanically renamed.

Configuration remains `factorn.conf`, with platform paths in [files.md](files.md); do not reuse a Bitcoin data directory. Upstream clone/run/package commands below require adaptation and validation before use. Current FACTOR downloads are on [releases](https://github.com/ProjectFactor/FACTOR/releases); see [mining reference](https://projectfactor.io/docs/mining). Record platform/toolchain/test evidence before advertising support.

## Historical upstream procedure

ANDROID BUILD NOTES
======================

This guide describes how to build and package the `bitcoin-qt` GUI for Android on Linux and macOS.

## Preparation

You will need to get the Android NDK and build dependencies for Android as described in [depends/README.md](../depends/README.md).

## Building and packaging

After the depends are built configure with one of the resulting prefixes and run `make && make apk` in `src/qt`.