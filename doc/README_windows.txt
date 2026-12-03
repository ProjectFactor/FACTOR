FACTOR Core on Windows
======================

FACTOR (formerly FACT0RN) is an independent factoring-proof-of-work blockchain
with the Deadpool integer-factorization bounty mechanism and native FACT coin.
It descends from Bitcoin Core v22.0 under the MIT license; Bitcoin binaries,
chain data and support services are not FACTOR installation instructions.

Current FACTOR releases: https://github.com/ProjectFactor/FACTOR/releases
Project knowledge: https://projectfactor.io/

See ../INSTALL.md and build-windows.md for platform status and build context.
The reviewed release assets were x86_64 Linux; a current Windows release/build
was not verified. GUI builds are named factorn-qt.exe and the daemon factornd.exe.
Do not infer artifact availability just from these build target names.

The default Windows data directory is %APPDATA%\Factorn\ and configuration
file is factorn.conf. Keep it separate from Bitcoin data. See files.md for
wallet backups and JSON-RPC-interface.md for authentication and private access.
Report FACTOR issues to https://github.com/ProjectFactor/FACTOR/issues;
consult ../SECURITY.md before reporting vulnerabilities.
