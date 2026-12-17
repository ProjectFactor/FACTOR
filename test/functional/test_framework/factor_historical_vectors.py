"""Historical FACTOR header, proof, and Deadpool compatibility vectors."""

import hashlib
from io import BytesIO
import json
import math
from pathlib import Path
import unittest

from .ghash import ghash_from_cblockheader
from .messages import CBlockHeader, CTransaction, ser_uint256
from .script import CScript, OP_ANNOUNCE, OP_ANNOUNCEVERIFY, OP_CHECKDIVVERIFY, OP_DROP, OP_TRUE, bn2vch


VECTORS = Path(__file__).resolve().parents[3] / "src" / "test" / "data" / "factor_historical_vectors.json"


class FactorHistoricalVectorsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.vectors = json.loads(VECTORS.read_text())

    def test_headers_and_proofs(self):
        previous = None
        for row in self.vectors["headers"]:
            with self.subTest(height=row["height"]):
                raw = bytes.fromhex(row["raw_header"])
                self.assertEqual(len(raw), 218)
                header = CBlockHeader()
                header.deserialize(BytesIO(raw))
                header.wOffset = header.wOffset[0]
                self.assertEqual(header.serialize(), raw)
                header.calc_sha256()
                self.assertEqual(header.hash, row["hash"])
                self.assertEqual(header.nBits, row["nBits"])
                if previous is not None and row["height"] == previous["height"] + 1:
                    self.assertEqual(f"{header.hashPrevBlock:064x}", previous["hash"])

                n = ghash_from_cblockheader(header, 1) + header.wOffset
                p = header.nP1
                self.assertEqual(n.bit_length(), header.nBits)
                self.assertEqual(p.bit_length(), (header.nBits + 1) // 2)
                self.assertEqual(n % p, 0)
                self.assertLessEqual(p, n // p)
                previous = row

    def test_chainwork_metadata(self):
        rows = self.vectors["headers"]
        self.assertEqual(len(rows), 23)
        self.assertTrue({173500, 173501, 173502, 173503}.issubset({row["height"] for row in rows}))
        self.assertEqual(rows[-1]["hash"], self.vectors["provenance"]["snapshot_tip"])
        self.assertEqual(rows[-1]["chainwork"], self.vectors["provenance"]["snapshot_chainwork"])
        for previous, current in zip(rows, rows[1:]):
            self.assertLess(previous["height"], current["height"])
            self.assertLess(int(previous["chainwork"], 16), int(current["chainwork"], 16))

    def test_subsidy_vectors(self):
        for row in self.vectors["headers"]:
            if "subsidy_base_units" not in row:
                continue  # getblockstats has no undo data for genesis
            with self.subTest(height=row["height"]):
                header = CBlockHeader()
                header.deserialize(BytesIO(bytes.fromhex(row["raw_header"])))
                factor_bits = header.nP1.bit_length()
                subsidy = int(11178600 * math.pow(2, factor_bits / 32.0)) | 1023
                self.assertEqual(subsidy, row["subsidy_base_units"])

    def test_deadpool_claim(self):
        record = self.vectors["deadpool_claim"]
        n, p = int(record["n"]), int(record["divisor"])
        self.assertGreater(p, 1)
        self.assertLess(p, n)
        self.assertEqual(n % p, 0)
        self.assertEqual(hashlib.sha256(bn2vch(n)).digest()[::-1].hex(), record["deadpoolid"])

        transactions = {}
        for kind in ("entry", "announcement", "claim"):
            item = record[kind]
            raw = bytes.fromhex(item["raw_tx"])
            stream = BytesIO(raw)
            transaction = CTransaction()
            transaction.deserialize(stream)
            self.assertEqual(stream.tell(), len(raw))
            self.assertEqual(transaction.serialize(), raw)
            transaction.rehash()
            self.assertEqual(transaction.hash, item["txid"])
            transactions[kind] = transaction

        entry = record["entry"]
        announcement = record["announcement"]
        claim = record["claim"]
        self.assertEqual(transactions["entry"].vout[entry["vout"]].nValue, entry["amount_base_units"])
        self.assertEqual(transactions["announcement"].vout[announcement["vout"]].nValue, announcement["burn_base_units"])
        self.assertGreaterEqual(announcement["burn_base_units"], 1_000_000)
        self.assertEqual(
            transactions["entry"].vout[entry["vout"]].scriptPubKey,
            CScript([bn2vch(n), OP_CHECKDIVVERIFY, OP_DROP, OP_ANNOUNCEVERIFY, OP_DROP, OP_DROP, OP_TRUE]),
        )
        self.assertEqual(len(transactions["claim"].vin), 1)
        claim_input = transactions["claim"].vin[0].prevout
        self.assertEqual(ser_uint256(claim_input.hash)[::-1].hex(), entry["txid"])
        self.assertEqual(claim_input.n, entry["vout"])
        self.assertEqual(len(transactions["claim"].vout), 1)
        self.assertEqual(transactions["claim"].vout[0].nValue, claim["payout_base_units"])
        claim_hash, disclosed_p = list(CScript(transactions["claim"].vin[0].scriptSig))
        self.assertEqual(disclosed_p, bn2vch(p))
        self.assertEqual(
            transactions["announcement"].vout[announcement["vout"]].scriptPubKey,
            CScript([OP_ANNOUNCE, claim_hash, bn2vch(n)]),
        )
        payout_script = transactions["claim"].vout[0].scriptPubKey
        commitment = hashlib.sha256(hashlib.sha256(bn2vch(p)).digest() + hashlib.sha256(payout_script).digest()).digest()
        self.assertEqual(claim_hash, commitment)
        self.assertEqual(claim["height"] - announcement["height"], 100)


if __name__ == "__main__":
    unittest.main()
