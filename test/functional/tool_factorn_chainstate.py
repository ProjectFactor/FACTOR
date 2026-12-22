#!/usr/bin/env python3
# Copyright (c) 2022-present The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Test the experimental FACTOR kernel chainstate tool on FACTOR networks.

FACTOR does not configure assumeutxo snapshot anchors. Exercise block
acceptance, persisted chainstate, duplicate handling, and malformed input.
"""

import os
import subprocess
from pathlib import Path

from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import assert_equal


class FactorChainstateTest(BitcoinTestFramework):
    def set_test_params(self):
        self.num_nodes = 2
        self.setup_clean_chain = True
        self.uses_wallet = False

    def skip_test_if_missing_module(self):
        self.skip_if_no_bitcoin_chainstate()

    def setup_network(self):
        # Mine on node 0 while node 1 stays at FACTOR's regtest genesis.
        self.add_nodes(2)
        self.start_nodes()

    def process_block(self, datadir, block_hex, *, expected_stdout=None, expected_stderr=None):
        command = self.get_binaries().chainstate_argv() + ["-regtest", str(datadir)]
        result = subprocess.run(
            command,
            input=block_hex + "\n",
            text=True,
            capture_output=True,
            timeout=30 * self.options.timeout_factor,
            check=True,
            env=dict(os.environ, FACTOR_VALIDATION_ROOT=self.options.tmpdir),
        )
        self.log.debug("Tool stdout: %s", result.stdout.strip())
        self.log.debug("Tool stderr: %s", result.stderr.strip())
        if expected_stdout is not None:
            assert expected_stdout in result.stdout, result.stdout
        if expected_stderr is not None:
            assert expected_stderr in result.stderr, result.stderr

    def run_test(self):
        miner, target = self.nodes
        testnet_dir = Path(self.options.tmpdir) / "tool_testnet"
        testnet_start = subprocess.run(
            self.get_binaries().chainstate_argv() + ["-testnet", str(testnet_dir)],
            input="",
            text=True,
            capture_output=True,
            timeout=30 * self.options.timeout_factor,
            check=True,
            env=dict(os.environ, FACTOR_VALIDATION_ROOT=self.options.tmpdir),
        )
        assert "38039464f800f026086985e81e6af3ceb35c2b93f042d79ab637d692eb002136" in testnet_start.stdout
        assert (testnet_dir / "announcedb").is_dir()

        without_root = dict(os.environ)
        without_root.pop("FACTOR_VALIDATION_ROOT", None)
        guard = subprocess.run(
            self.get_binaries().chainstate_argv() + ["-regtest", str(target.chain_path)],
            input="",
            text=True,
            capture_output=True,
            timeout=30 * self.options.timeout_factor,
            env=without_root,
        )
        assert guard.returncode != 0
        assert "FACTOR_VALIDATION_ROOT" in guard.stderr

        block_hashes = self.generate(miner, 2, sync_fun=self.no_op)
        assert_equal(target.getblockcount(), 0)
        target.stop_node()
        datadir = target.chain_path

        self.log.info("Connect two FACTOR factoring-PoW blocks with %s", self.get_binaries().chainstate_argv())
        first_block = miner.getblock(block_hashes[0], 0)
        second_block = miner.getblock(block_hashes[1], 0)
        self.process_block(datadir, first_block, expected_stdout="Block tip changed", expected_stderr="Block has not yet been rejected")
        self.process_block(datadir, first_block, expected_stderr="duplicate")
        self.process_block(datadir, second_block, expected_stdout="Block tip changed", expected_stderr="Block has not yet been rejected")

        self.process_block(datadir, "00", expected_stderr="Block decode failed")
        self.process_block(datadir, "0", expected_stderr="Block hex decode failed")
        self.process_block(datadir, "zz", expected_stderr="Block hex decode failed")
        self.process_block(datadir, "", expected_stderr="Empty line found")


if __name__ == "__main__":
    FactorChainstateTest(__file__).main()
