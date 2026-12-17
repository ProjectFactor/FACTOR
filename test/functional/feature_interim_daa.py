#!/usr/bin/env python3
# Copyright (c) 2024 The FACT0RN developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Test interim DAA BIP9 activation with regtest's fixed difficulty.

Retargeting and expiry are covered by synthetic C++ tests in pow_tests.cpp.
"""

from test_framework.blocktools import (
    NORMAL_GBT_REQUEST_PARAMS,
    create_block,
)
from test_framework.messages import msg_block
from test_framework.p2p import P2PInterface
from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import assert_equal

# Interim DAA parameters (from consensus/params.h)
INTERIM_DAA_PERIOD = 42
INTERIM_DAA_THRESHOLD = 40
INTERIM_DAA_BIT = 25

# Version bits
VERSIONBITS_TOP_BITS = 0x20000000
INTERIM_DAA_VERSION = VERSIONBITS_TOP_BITS | (1 << INTERIM_DAA_BIT)
NO_SIGNAL_VERSION = VERSIONBITS_TOP_BITS

# Target block time in seconds (30 minutes)
TARGET_BLOCK_TIME = 30 * 60


class InterimDAATest(BitcoinTestFramework):
    def set_test_params(self):
        self.num_nodes = 1
        self.setup_clean_chain = True

        # Prevent `[net] [net.cpp:1336] [InactivityCheck] socket receive timeout: 117243310s peer=0`
        # Somehow node freezes with 9223372036854775807, so we use 2^62
        self.extra_args = [[f"-peertimeout={2**62}"]]

    def setup_network(self):
        self.setup_nodes()

    # =========================================================================
    # Helper Methods
    # =========================================================================

    def send_blocks(
        self,
        peer,
        node,
        numblocks: int,
        version: int,
        time_per_block: int = TARGET_BLOCK_TIME,
    ) -> list[str]:
        """
        Send numblocks to peer with specified version and timing.

        Uses getblocktemplate to obtain the correct nBits value for each block,
        Uses setmocktime to control the node's time perception.

        Args:
            peer: P2P connection
            node: Node RPC interface
            numblocks: Number of blocks to send
            version: Block version (for signaling)
            time_per_block: Seconds between blocks (for DAA testing)

        Returns:
            List of block hashes created
        """
        tip_header = node.getblockheader(node.getbestblockhash())
        block_time = tip_header["time"] + time_per_block
        hashes = []
        expected_height = node.getblockcount() + 1

        for _ in range(numblocks):
            # Set mocktime so getblocktemplate returns correct curtime and bits
            node.setmocktime(block_time)

            # Get block template with correct nBits from the node
            tmpl = node.getblocktemplate(NORMAL_GBT_REQUEST_PARAMS)
            tmpl_bits = tmpl["bits"]
            tmpl_height = tmpl["height"]

            # Create block using template
            block = create_block(tmpl=tmpl, ntime=block_time)
            block.nVersion = version
            block.solve()

            # Log for progress tracking
            if expected_height % INTERIM_DAA_PERIOD == 0:
                self.log.info(
                    f"DAA boundary block {expected_height}: nBits={block.nBits}"
                )

            peer.send_message(msg_block(block))

            # Wait for the block to be connected to the chain, not just received.
            # sync_with_ping() only waits for ping/pong, but the block connection
            # might still be pending. We need to wait for the height to increase.
            try:
                self.wait_until(
                    lambda: node.getblockcount() >= expected_height, timeout=10
                )
            except AssertionError:
                self.log.error(
                    f"Block {expected_height} not accepted. Template bits={tmpl_bits}, height={tmpl_height}"
                )
                raise

            block_time += time_per_block
            hashes.append(block.sha256)
            expected_height += 1

        # Clear mocktime after mining
        node.setmocktime(0)
        return hashes

    def get_softfork_status(self, node, deployment: str = "interim_daa"):
        """Get the status of a softfork deployment."""
        info = node.getblockchaininfo()
        return info["softforks"].get(deployment, {})

    def check_interim_daa_status(self, node, expected_status, expected_active):
        """Verify interim_daa deployment status."""
        sf = self.get_softfork_status(node)
        assert_equal(sf["type"], "bip9")
        assert_equal(sf["bip9"]["status"], expected_status)
        assert_equal(sf["active"], expected_active)
        return sf

    def get_next_block_bits(self, node):
        """Get nBits from the next block template."""
        tmpl = node.getblocktemplate(NORMAL_GBT_REQUEST_PARAMS)
        return tmpl["bits"]

    # =========================================================================
    # Phase 1: BIP9 State Machine Tests
    # =========================================================================

    def test_defined_state(self, node, peer):
        """Verify DEFINED -> STARTED transition at block 84."""
        self.log.info("=== Phase 1a: Testing DEFINED -> STARTED transition ===")

        # Verify initial state is DEFINED
        self.check_interim_daa_status(node, "defined", False)
        self.log.info("Initial state: DEFINED")

        # Mine through DEFINED period
        self.log.info(f"Mining {INTERIM_DAA_PERIOD} blocks to exit DEFINED state...")
        self.send_blocks(peer, node, INTERIM_DAA_PERIOD, NO_SIGNAL_VERSION)

        # Verify transition to STARTED
        self.check_interim_daa_status(node, "started", False)
        assert_equal(node.getblockcount(), INTERIM_DAA_PERIOD)
        self.log.info(f"Transitioned to STARTED at height {node.getblockcount()}")

    def test_threshold_failure(self, node, peer):
        """Verify 39/42 signals does NOT trigger LOCKED_IN (stays STARTED)."""
        self.log.info("=== Phase 1b: Testing threshold failure (39/42) ===")

        # Mine 39 signaling blocks (one below threshold)
        below_threshold = INTERIM_DAA_THRESHOLD - 1
        self.log.info(f"Mining {below_threshold} signaling blocks (below threshold)...")
        self.send_blocks(peer, node, below_threshold, INTERIM_DAA_VERSION)

        # Mine remaining non-signaling blocks to complete period
        remaining = INTERIM_DAA_PERIOD - below_threshold
        self.log.info(f"Mining {remaining} non-signaling blocks...")
        self.send_blocks(peer, node, remaining, NO_SIGNAL_VERSION)

        # Verify still in STARTED (threshold not met)
        self.check_interim_daa_status(node, "started", False)
        assert_equal(node.getblockcount(), INTERIM_DAA_PERIOD * 2)
        self.log.info(
            f"{below_threshold}/{INTERIM_DAA_PERIOD} signals: stays STARTED at height {node.getblockcount()}"
        )

    def test_threshold_success(self, node, peer):
        """Verify 40/42 signals triggers LOCKED_IN."""
        self.log.info("=== Phase 1c: Testing threshold success (40/42) ===")

        # Mine exactly threshold signaling blocks
        self.log.info(f"Mining {INTERIM_DAA_THRESHOLD} signaling blocks...")
        self.send_blocks(peer, node, INTERIM_DAA_THRESHOLD, INTERIM_DAA_VERSION)

        # Mine remaining non-signaling blocks
        remaining = INTERIM_DAA_PERIOD - INTERIM_DAA_THRESHOLD
        self.log.info(f"Mining {remaining} non-signaling blocks...")
        self.send_blocks(peer, node, remaining, NO_SIGNAL_VERSION)

        # Verify LOCKED_IN
        self.check_interim_daa_status(node, "locked_in", False)
        locked_in_height = node.getblockcount()
        assert_equal(locked_in_height, INTERIM_DAA_PERIOD * 3)
        self.log.info(
            f"{INTERIM_DAA_THRESHOLD}/{INTERIM_DAA_PERIOD} signals: LOCKED_IN at height {locked_in_height}"
        )

    def test_locked_in_to_active(self, node, peer):
        """Verify activation and regtest's no-retarget rule with fast blocks."""
        self.log.info(
            "=== Phase 1d: Testing LOCKED_IN -> ACTIVE transition behavior ==="
        )

        bits_before_activation = self.get_next_block_bits(node)
        locked_in_height = node.getblockcount()

        # Mine one more period to activate
        self.log.info(f"Mining {INTERIM_DAA_PERIOD} blocks to activate...")
        self.send_blocks(peer, node, INTERIM_DAA_PERIOD, NO_SIGNAL_VERSION, 1)

        # Verify ACTIVE
        sf = self.check_interim_daa_status(node, "active", True)
        activation_height = sf["bip9"]["since"]

        # Verify activation height matches expectation
        expected_activation = locked_in_height + INTERIM_DAA_PERIOD
        assert_equal(activation_height, expected_activation)
        assert_equal(node.getblockcount(), INTERIM_DAA_PERIOD * 4)

        # Regtest disables retargeting even when the deployment is active.
        bits_after_activation = self.get_next_block_bits(node)
        assert_equal(int(node.getblockheader(node.getbestblockhash())["bits"]), bits_before_activation)
        assert_equal(bits_after_activation, bits_before_activation)

        self.log.info(
            f"ACTIVE at height {activation_height}; regtest nBits remains {bits_after_activation}"
        )

    # =========================================================================
    # Main Test Runner
    # =========================================================================

    def run_test(self):
        """Main test runner - builds single continuous chain."""
        node = self.nodes[0]
        peer = node.add_p2p_connection(P2PInterface())

        self.log.info("=" * 60)
        self.log.info("Starting interim DAA test - single continuous chain")
        self.log.info("=" * 60)

        self.test_defined_state(node, peer)
        self.test_threshold_failure(node, peer)
        self.test_threshold_success(node, peer)
        self.test_locked_in_to_active(node, peer)

        self.log.info("=" * 60)
        self.log.info(
            f"Interim DAA activation test passed at height {node.getblockcount()}"
        )
        self.log.info("=" * 60)


if __name__ == "__main__":
    InterimDAATest().main()
