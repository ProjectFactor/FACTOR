# FACTOR contributed tools

These tools include code inherited from Bitcoin Core. Review each tool's
network assumptions before using it with FACTOR. The v32 integration is
guarded against production node startup and is not a release.

| Area | Use |
| --- | --- |
| [Developer tools](devtools/README.md) | Repository maintenance and generated documentation |
| [Service templates](init/README.md) | FACTOR daemon packaging examples |
| [Completions](completions/README.md) | Bash and fish command completions for FACTOR binaries |
| [QoS](qos/README.md) | Linux P2P traffic shaping example, defaulting to mainnet port 30030 |
| [ASMap](asmap/README.md) | Encode and compare network AS maps |
| [Linearize](linearize/README.md) | FACTOR block linearization tooling |
| [MacDeploy](macdeploy/README.md) | macOS packaging helpers |
| [UTXO to SQLite](utxo-tools/utxo_to_sqlite.py) | Convert a FACTOR UTXO snapshot to SQLite |
| [Signet](signet/README.md) | Bitcoin-only tools unavailable on FACTOR |

The inherited `verify-binaries` and `verify-commits` directories reflect
Bitcoin Core's signing infrastructure. They are not FACTOR release
verification instructions. The [release gates](../doc/release-process.md)
describe what must be validated before publication.
