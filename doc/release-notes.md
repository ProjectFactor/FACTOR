# FACTOR Core v32.1.0

FACTOR Core v32.1.0 updates the node and wallet while retaining FACTOR’s network and consensus rules. Builds are available for Linux and Windows x86-64.

## Key changes

- **GUI wallet available:** This release includes the FACTOR GUI wallet for Linux and Windows x86-64, with clearer progress during startup.
- **Deadpool fees:** New claim-fee rules require 95% miner signaling before activation. Installing this release does not activate them; check `getdeploymentinfo` for the current state. Announcements can use an estimated or manually chosen fee.
- **Bounty claims:** After activation, an announcement commits to a fixed miner fee. Later eligible bounties increase the solver’s payout while that fee stays fixed. Existing bounties remain claimable.
- **RPC responses:** `claimdeadpooltxs` and `claimdeadpoolid` now return an object with `hex`, `selected_fee`, and `announcements`. Applications expecting a bare hex string should read the `hex` field.
- **Connectivity:** Additional observed mainnet peers help new nodes find connections.

## Downloads and upgrading

The full Linux tarball and Windows ZIP include the node, GUI wallet, and command-line tools. The node and GUI wallet are also available as separate downloads. Verify each file against `SHA256SUMS`; run `chmod +x` before using a separately downloaded Linux executable.

Back up wallets and stop the old node before upgrading. Keep its data directory, then confirm the new version starts and synchronizes. The Windows binaries are unsigned; native Windows execution has not been verified for this release.
