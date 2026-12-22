#!/usr/bin/env python3
# Copyright (c) 2025-present The Bitcoin Core developers
# Copyright (c) 2026 The FACTOR developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.
"""Check FACTOR ASERT and factor-size rewards on existing testnet3.

The fixed mainnet boundary vectors come from the December 9 chain copy.
The live chain here is testnet3, where ASERT is always active and nBits can
be exercised with small factoring proofs. No Bitcoin retarget fixture is used.
"""

from io import BytesIO
import json
import math
from pathlib import Path

from test_framework.blocktools import create_block
from test_framework.messages import BLOCK_HEADER_SIZE, CBlockHeader
from test_framework.test_framework import BitcoinTestFramework
from test_framework.util import assert_equal


VECTORS = Path(__file__).resolve().parents[2] / 'src/test/data/factor_historical_vectors.json'
BOUNDARY_BITS = {
    172157: 456, 172158: 450,   # Interim DAA activation
    173501: 394, 173502: 394,   # Interim DAA expiry
    176063: 394, 176064: 394,   # ASERT activation and anchor
    185627: 342,                # Fixed snapshot tip
}
BOUNDARY_SUBSIDIES = {
    172157: 1560365055,
    172158: 1462193151,
    173501: 797266943,
    176064: 797266943,
    185627: 453959679,
}


class FactorAsertTest(BitcoinTestFramework):
    def set_test_params(self):
        self.num_nodes = 1
        self.setup_clean_chain = True
        self.chain = 'testnet3'

    def check_historical_boundaries(self):
        rows = json.loads(VECTORS.read_text())['headers']
        by_height = {row['height']: row for row in rows}
        for previous, current in zip(rows, rows[1:]):
            assert previous['height'] < current['height']
            assert int(previous['chainwork'], 16) < int(current['chainwork'], 16)
            if current['height'] == previous['height'] + 1:
                header = CBlockHeader()
                header.deserialize(BytesIO(bytes.fromhex(current['raw_header'])))
                assert_equal(f'{header.hashPrevBlock:064x}', previous['hash'])
        for height, bits in BOUNDARY_BITS.items():
            row = by_height[height]
            header = CBlockHeader()
            raw = bytes.fromhex(row['raw_header'])
            assert_equal(len(raw), BLOCK_HEADER_SIZE)
            header.deserialize(BytesIO(raw))
            assert_equal(header.serialize(), raw)
            assert_equal(header.hash_hex, row['hash'])
            assert_equal(header.nBits, bits)
            factor_bits = header.nP1.bit_length()
            assert_equal(factor_bits, (bits + 1) // 2)
            reward = int(11178600 * math.pow(2, factor_bits / 32.0)) | 1023
            assert_equal(reward, row['subsidy_base_units'])
            if height in BOUNDARY_SUBSIDIES:
                assert_equal(row['subsidy_base_units'], BOUNDARY_SUBSIDIES[height])
        assert_equal(by_height[185627]['hash'], '07c3b73c772db40e3c9e7fa19cbecdfb2291d01dfd8094963ef6ab8af4ddc127')

    def next_bits(self):
        return self.nodes[0].getmininginfo()['next']['bits']

    def submit_mined_block(self, ntime):
        node = self.nodes[0]
        height = node.getblockcount() + 1
        bits = self.next_bits()
        block = create_block(hashprev=int(node.getbestblockhash(), 16), height=height, ntime=ntime, nBits=bits)
        block.solve()
        assert_equal(node.submitblock(block.serialize().hex()), None)
        assert_equal(node.getblockcount(), height)
        assert_equal(node.getbestblockhash(), block.hash_hex)
        assert_equal(int(node.getblockheader(block.hash_hex)['bits']), bits)
        assert_equal(node.getblockstats(height)['subsidy'], block.vtx[0].vout[0].nValue)
        return block

    def run_test(self):
        self.check_historical_boundaries()
        node = self.nodes[0]
        # The isolated testnet datadir is small; clear its expected startup
        # estimate about 40 GB of future block-file disk space.
        node.stderr.seek(0)
        node.stderr.truncate()
        assert_equal(node.getblockchaininfo()['chain'], 'test')
        assert_equal(self.next_bits(), 32)

        genesis_time = node.getblockheader(node.getbestblockhash())['time']
        first = self.submit_mined_block(genesis_time + 1)
        assert_equal(first.nBits, 32)

        # ASERT is anchored at testnet3 block 1. Short intervals must raise
        # nBits, which is a factoring challenge length, not a hash target.
        for offset in range(2, 21):
            self.submit_mined_block(genesis_time + offset)
        fast_bits = self.next_bits()
        assert fast_bits > 32, fast_bits

        # ASERT uses the preceding block's time. This delayed block still
        # uses fast_bits; the next candidate must become easier.
        delayed = self.submit_mined_block(genesis_time + 20 + 7200)
        assert_equal(delayed.nBits, fast_bits)
        slow_bits = self.next_bits()
        assert slow_bits < fast_bits, (slow_bits, fast_bits)
        self.log.info('Testnet3 ASERT nBits: 32 -> %s fast -> %s after delayed block', fast_bits, slow_bits)

        # Rebuild this FACTOR testnet3 chain from its block files and verify
        # that the tip, accumulated work, and UTXO set survive a reindex.
        before = node.getblockchaininfo()
        coins_before = node.gettxoutsetinfo()
        self.restart_node(0, extra_args=['-reindex'])
        after = node.getblockchaininfo()
        coins_after = node.gettxoutsetinfo()
        for key in ('blocks', 'bestblockhash', 'chainwork'):
            assert_equal(after[key], before[key])
        for key in ('height', 'bestblock', 'txouts', 'total_amount', 'hash_serialized_3'):
            assert_equal(coins_after[key], coins_before[key])


if __name__ == '__main__':
    FactorAsertTest(__file__).main()
