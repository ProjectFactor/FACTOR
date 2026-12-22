#!/usr/bin/env python3
# Copyright (c) 2021-present The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Test FACTOR UTXO snapshot export and rejection without activation anchors.

FACTOR has no configured AssumeUTXO hashes. Loading a snapshot must fail before
creating a second chainstate; activation tests need a reviewed FACTOR anchor.
"""

from pathlib import Path

from test_framework.messages import MAGIC_BYTES
from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import assert_equal, assert_raises_rpc_error, sha256sum_file


class AssumeutxoTest(BitcoinTestFramework):
    def set_test_params(self):
        self.setup_clean_chain = True
        self.num_nodes = 1

    def assert_no_snapshot_chainstate(self, tip):
        node = self.nodes[0]
        assert_equal(node.getbestblockhash(), tip)
        chainstates = node.getchainstates()["chainstates"]
        assert_equal(len(chainstates), 1)
        assert_equal(chainstates[0]["bestblockhash"], tip)
        assert not (node.chain_path / "chainstate_snapshot").exists()

    def run_test(self):
        node = self.nodes[0]
        self.generate(node, 120)
        tip = node.getbestblockhash()
        stats = node.gettxoutsetinfo("hash_serialized_3")

        self.log.info("Export a FACTOR regtest snapshot at the active tip")
        latest = node.dumptxoutset("factor-utxo-latest.dat", "latest")
        assert_equal(latest["base_hash"], tip)
        assert_equal(latest["base_height"], 120)
        assert_equal(latest["txoutset_hash"], stats["hash_serialized_3"])
        assert_equal(latest["coins_written"], stats["txouts"])
        assert Path(latest["path"]).is_file()
        assert_raises_rpc_error(-8, "already exists", node.dumptxoutset, "factor-utxo-latest.dat", "latest")

        self.log.info("A default rollback requires a configured FACTOR anchor")
        assert_raises_rpc_error(
            -8, "No AssumeUTXO snapshot heights are configured for this FACTOR network",
            node.dumptxoutset, "factor-utxo-default-rollback.dat", "rollback")
        assert not (node.chain_path / "factor-utxo-default-rollback.dat").exists()

        self.log.info("Explicit height and hash rollback still export the same FACTOR UTXO set")
        rollback_height = 110
        rollback_hash = node.getblockhash(rollback_height)
        by_height = node.dumptxoutset("factor-utxo-height.dat", rollback=rollback_height)
        by_hash = node.dumptxoutset("factor-utxo-hash.dat", rollback=rollback_hash)
        for result in [by_height, by_hash]:
            assert_equal(result["base_height"], rollback_height)
            assert_equal(result["base_hash"], rollback_hash)
        assert_equal(by_height["txoutset_hash"], by_hash["txoutset_hash"])
        assert_equal(sha256sum_file(by_height["path"]), sha256sum_file(by_hash["path"]))
        self.assert_no_snapshot_chainstate(tip)

        self.log.info("A valid export cannot activate without a FACTOR anchor")
        assert_raises_rpc_error(
            -32603, "assumeutxo block hash in snapshot metadata not recognized",
            node.loadtxoutset, latest["path"])
        self.assert_no_snapshot_chainstate(tip)

        snapshot = Path(latest["path"]).read_bytes()
        bad_path = Path(latest["path"]).with_name("factor-utxo-invalid.dat")
        self.log.info("Reject corrupt metadata and other FACTOR network snapshots")
        cases = [
            (b"\xff" * 5 + snapshot[5:], "Invalid UTXO set snapshot magic bytes"),
            (snapshot[:5] + (0).to_bytes(2, "little") + snapshot[7:], "does not match any of the supported versions"),
        ]
        for network in ["mainnet", "testnet3"]:
            cases.append((snapshot[:7] + MAGIC_BYTES[network] + snapshot[11:], "does not match the network of this node (regtest)"))
        for data, error in cases:
            bad_path.write_bytes(data)
            assert_raises_rpc_error(-22, error, node.loadtxoutset, str(bad_path))
            self.assert_no_snapshot_chainstate(tip)
        bad_path.unlink()

        missing = node.chain_path / "factor-utxo-missing.dat"
        assert_raises_rpc_error(-8, "Couldn't open file", node.loadtxoutset, str(missing))
        self.assert_no_snapshot_chainstate(tip)

        self.restart_node(0)
        self.assert_no_snapshot_chainstate(tip)


if __name__ == "__main__":
    AssumeutxoTest(__file__).main()
