# Preparing a FACTOR Core release

This v32.1 integration tree is **pre-release**. The production daemon, wallet
tool, and GUI have startup guards. Do not publish or deploy it as a FACTOR
node until the guards are removed following validation. The Bitcoin Core
v32.1 [upstream release procedure](https://github.com/bitcoin/bitcoin/blob/v32.1/doc/release-process.md)
is engineering provenance, not FACTOR release authority.

## Release gates

1. Freeze an exact FACTOR source commit and record imported Bitcoin Core
   commits, local changes, build options, and the intended supported networks:
   mainnet, testnet3, and regtest.
2. Review consensus differences from the current FACTOR release: factoring
   header and proof, difficulty/deployments, chainwork, subsidy, Deadpool,
   serialization, checkpoints, future-block time limits, and every old/new
   rule boundary. Preserve the chain's existing identity. Verify FACTOR's
   retained fee, wallet RBF, opt-in replacement, and peer defaults separately
   from other upstream relay-policy changes. Decide data-carrier, automatic
   port-mapping, inbound relay, and RPC capacity defaults before release.
3. Validate from genesis through the agreed historical mainnet reference
   height **185,627** (December 9, 2026) on a disposable copy. Exercise
   reindex, restart, indexes, pruning boundaries, wallet migration, and
   old/new node and peer interactions where applicable. The reference height
   is a fixed validation fixture, not a claim about current tip. A pruned node
   with an unversioned announcement database needs complete block data to
   rebuild it; test that upgrade path before supporting it. Do not promise a
   v22 downgrade after new extended-amount coin records are written. A mainnet
   replay does not validate historical testnet3 data; replay testnet3 separately
   before claiming that network's upgrade path is validated.
4. Run the FACTOR unit, functional, fuzz, and platform test gates for the
   exact commit. Record passes, failures, skipped cases, toolchains, and
   environment limits. Confirm FACTOR-specific fixtures rather than treating
   inherited Bitcoin test data as chain validation.
5. Inspect built and installed artifacts on each intended platform: executable
   names, default data/config paths, library linkage, manpages, GUI strings,
   signing inputs, archives, and update instructions. Verify release notes,
   checksums, and approved signatures. Do not claim an untested platform.
6. Resolve private security disclosure and supported-version policy with
   maintainers. Prepare upgrade, backup, rollback, and peer compatibility
   guidance. Keep the [security guidance](../SECURITY.md) and [documentation
   index](README.md) aligned with the published artifacts.

Release publication, tagging, pushing, deployment, and external account
changes require explicit maintainer authorization. FACTOR's
[release page](https://github.com/ProjectFactor/FACTOR/releases) is the
project destination; Bitcoin Core upload sites, keys, support channels,
translation services, and package stores do not apply automatically.
