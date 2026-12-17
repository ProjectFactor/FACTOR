#!/usr/bin/env python3
# Copyright (c) 2015-2020 The Bitcoin Core developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Test behavior of -maxuploadtarget.

* Verify that getdata requests for old blocks (>1week) are dropped
if uploadtarget has been reached.
* Verify that getdata requests for recent blocks are respected even
if uploadtarget has been reached.
* Verify that the upload counters are reset after 24 hours.
"""
from collections import defaultdict
import time

from test_framework.messages import CInv, MAX_BLOCK_BASE_SIZE, MSG_BLOCK, msg_getdata
from test_framework.blocktools import WITNESS_SCALE_FACTOR
from test_framework.p2p import P2PInterface
from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import assert_equal, mine_large_block

# The node reserves one maximum-size serialized block for every 10-minute slot
# remaining in its 24-hour upload cycle. FACTOR's block cap is 80 MB.
MAX_BLOCK_SERIALIZED_SIZE = MAX_BLOCK_BASE_SIZE * WITNESS_SCALE_FACTOR
UPLOAD_TARGET_MIB = 11000  # 11.52 GB reserved, leaving ~14 MB for old blocks

class TestP2PConn(P2PInterface):
    def __init__(self):
        super().__init__()
        self.block_receive_map = defaultdict(int)

    def on_inv(self, message):
        pass

    def on_block(self, message):
        message.block.calc_sha256()
        self.block_receive_map[message.block.sha256] += 1

class MaxUploadTest(BitcoinTestFramework):

    def set_test_params(self):
        self.setup_clean_chain = True
        self.num_nodes = 1
        self.extra_args = [[
            f"-maxuploadtarget={UPLOAD_TARGET_MIB}",
            "-acceptnonstdtxn=1",
            "-peertimeout=9999",  # bump because mocktime might cause a disconnect otherwise
        ]]
        self.supports_cli = False

        # Cache for utxos, as the listunspent may take a long time later in the test
        self.utxo_cache = []

    def skip_test_if_missing_module(self):
        self.skip_if_no_wallet()

    def run_test(self):
        # Before we connect anything, we first set the time on the node
        # to be in the past, otherwise things break because the CNode
        # time counters can't be reset backward after initialization
        old_time = int(time.time() - 2*60*60*24*7)
        self.nodes[0].setmocktime(old_time)

        # Generate some old blocks
        self.nodes[0].generate(130)

        # p2p_conns[0] will only request old blocks
        # p2p_conns[1] will only request new blocks
        # p2p_conns[2] will test resetting the counters
        p2p_conns = []

        for _ in range(3):
            p2p_conns.append(self.nodes[0].add_p2p_connection(TestP2PConn()))

        # Now mine a big block
        mine_large_block(self.nodes[0], self.utxo_cache)

        # Store the hash; we'll request this later
        big_old_block = self.nodes[0].getbestblockhash()
        old_block_size = self.nodes[0].getblock(big_old_block, True)['size']
        big_old_block = int(big_old_block, 16)

        # Advance to two days ago
        self.nodes[0].setmocktime(int(time.time()) - 2*60*60*24)

        # Mine one more block, so that the prior block looks old
        mine_large_block(self.nodes[0], self.utxo_cache)

        # We'll be requesting this new block too
        big_new_block = self.nodes[0].getbestblockhash()
        big_new_block = int(big_new_block, 16)

        # p2p_conns[0] will test what happens if we just keep requesting the
        # the same big old block too many times (expect: disconnect)

        getdata_request = msg_getdata()
        getdata_request.inv.append(CInv(MSG_BLOCK, big_old_block))

        uploadtarget = self.nodes[0].getnettotals()['uploadtarget']
        daily_buffer = uploadtarget['timeframe'] // 600 * MAX_BLOCK_SERIALIZED_SIZE
        assert old_block_size < uploadtarget['target'] - daily_buffer

        # The mocktime jump starts a fresh upload cycle on the next outbound
        # message. Request old blocks until the node's historical quota closes.
        p2p_conns[0].sync_with_ping()
        assert self.nodes[0].getnettotals()['uploadtarget']['serve_historical_blocks']
        success_count = 0
        while self.nodes[0].getnettotals()['uploadtarget']['serve_historical_blocks']:
            p2p_conns[0].send_and_ping(getdata_request)
            success_count += 1
            assert_equal(p2p_conns[0].block_receive_map[big_old_block], success_count)
            assert success_count < 100

        assert success_count > 0

        assert_equal(len(self.nodes[0].getpeerinfo()), 3)
        p2p_conns[0].send_message(getdata_request)
        p2p_conns[0].wait_for_disconnect()
        assert_equal(len(self.nodes[0].getpeerinfo()), 2)
        self.log.info("Peer 0 disconnected after downloading old block too many times")

        # A recent block stays available after the historical quota closes.
        getdata_request.inv = [CInv(MSG_BLOCK, big_new_block)]
        for i in range(20):
            p2p_conns[1].send_and_ping(getdata_request)
            assert_equal(p2p_conns[1].block_receive_map[big_new_block], i+1)

        self.log.info("Peer 1 able to repeatedly download recent block")

        # But if p2p_conns[1] tries for an old block, it gets disconnected too.
        getdata_request.inv = [CInv(MSG_BLOCK, big_old_block)]
        p2p_conns[1].send_message(getdata_request)
        p2p_conns[1].wait_for_disconnect()
        assert_equal(len(self.nodes[0].getpeerinfo()), 1)

        self.log.info("Peer 1 disconnected after trying to download old block")

        self.log.info("Advancing system time on node to clear counters...")

        # If we advance the time by 24 hours, then the counters should reset,
        # and p2p_conns[2] should be able to retrieve the old block.
        self.nodes[0].setmocktime(int(time.time()))
        p2p_conns[2].sync_with_ping()
        assert self.nodes[0].getnettotals()['uploadtarget']['serve_historical_blocks']
        p2p_conns[2].send_and_ping(getdata_request)
        assert_equal(p2p_conns[2].block_receive_map[big_old_block], 1)

        self.log.info("Peer 2 able to download old block")

        self.nodes[0].disconnect_p2ps()

        self.log.info("Recent blocks remain available beyond the 1 MiB total upload target")
        self.restart_node(0, ["-maxuploadtarget=1"])

        peer = self.nodes[0].add_p2p_connection(TestP2PConn())
        getdata_request.inv = [CInv(MSG_BLOCK, big_new_block)]
        for i in range(20):
            peer.send_and_ping(getdata_request)
            assert_equal(peer.block_receive_map[big_new_block], i + 1)
        assert self.nodes[0].getnettotals()['uploadtarget']['target_reached']

        getdata_request.inv = [CInv(MSG_BLOCK, big_old_block)]
        peer.send_message(getdata_request)
        peer.wait_for_disconnect()

        self.log.info("Restarting node 0 with download permission and 1 MiB maxuploadtarget")
        self.restart_node(0, ["-whitelist=download@127.0.0.1", "-maxuploadtarget=1"])

        # Reconnect to self.nodes[0]
        peer = self.nodes[0].add_p2p_connection(TestP2PConn())

        # Retrieve recent blocks beyond the 1 MiB limit.
        getdata_request.inv = [CInv(MSG_BLOCK, big_new_block)]
        for i in range(20):
            peer.send_and_ping(getdata_request)
            assert_equal(peer.block_receive_map[big_new_block], i+1)

        getdata_request.inv = [CInv(MSG_BLOCK, big_old_block)]
        peer.send_and_ping(getdata_request)

        self.log.info("Peer still connected after trying to download old block (download permission)")
        peer_info = self.nodes[0].getpeerinfo()
        assert_equal(len(peer_info), 1)  # node is still connected
        assert_equal(peer_info[0]['permissions'], ['download'])


if __name__ == '__main__':
    MaxUploadTest().main()
