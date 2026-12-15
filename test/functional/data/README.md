# FACTOR chain fixtures

`src/test/data/factor_historical_vectors.json` records 23 headers from the
fixed December 9 mainnet copy through height 185,627. `mining_mainnet.py`
checks its difficulty and reward boundaries, then constructs a short chain on
FACTOR testnet3 to exercise ASERT with small factoring proofs.

The inherited Bitcoin SHA256d alternate-mainnet block fixture was removed.
