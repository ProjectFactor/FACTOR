# Monetary policy and supply accounting

FACTOR combines a factor-size-dependent block subsidy with transaction fees and unspendable Deadpool announcement outputs. Its issuance is not Bitcoin's height-based halving schedule.

Reviewed source: [`e224c5277`](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/chainparams.cpp), version fields 6.0.43; documentation review December 2, 2026. This is a descriptive engineering reference. The applicable implementation and validated chain state determine active behavior; release publication alone does not prove activation.

## Units and subsidy

[`amount.h`](../src/amount.h) defines signed 64-bit `CAmount` and `COIN=100000000`: one FACT equals 100,000,000 base units (called satoshis in inherited source). `MAX_MONEY=46116860184*COIN` is a consensus range check, not a 21-million issuance cap or proof of unlimited representable supply. Use the value in code; nearby inherited comments contain inconsistent numerical descriptions.

[`GetBlockSubsidy`](../src/validation.cpp) imports the submitted factor and obtains its bit length `b`. It returns zero for the template/sentinel case `b=1`, or if `b != ceil(nBits/2)`. For qualifying sizes:

```text
r = 11178600 * pow(2, b/32.0f)   # evaluated as double in C++
rewardFinal = uint64_t(r) | 1023
```

For a positive representable result, conversion truncates, and bitwise OR sets the low ten bits. Equivalently, with `u=floor(r)`, the result is `1024*floor(u/1024)+1023`. This is not ordinary rounding to the nearest multiple. The implementation's floating-point evaluation and integer conversion are consensus-sensitive; an idealized real-number formula alone is insufficient for a new implementation.

The unrounded reward doubles every 32 factor bits, corresponding to 64 difficulty bits when comparing like parity. It is rule-defined and size-dependent, not proportional to measured time, electricity or a solver's actual cost. [Block assembly](../src/miner.cpp) supplies a placeholder factor with the expected bit length to calculate the template reward before solving.

| Illustrative `nBits` | Factor bits | Final base units | FACT | Minimum whole 0.01-FACT burns offsetting subsidy |
| --- | --- | --- | --- | --- |
| 256 | 128 | 178857983 | 1.78857983 | 179 |
| 384 | 192 | 715430911 | 7.15430911 | 716 |
| 512 | 256 | 2861722623 | 28.61722623 | 2,862 |

These are arithmetic scenarios, not current difficulty, issuance or demand. Even the counts shown do not demonstrate that a block can carry that many suitably sized transactions; block weight, transaction policy and one-announcement-per-integer rules constrain feasibility.

## Actual issuance and destruction

`ConnectBlock` caps total coinbase outputs at `subsidy + transaction fees`; a miner can claim less. Ordinary fees transfer existing value when collected; bounty funding and settlement are also transfers. Underclaiming reward or fees reduces realized supply relative to the allowed reward.

For an accounting convention that subtracts provably unspendable outputs, let `R` be allowed subsidy, `F` fees, `C` actual coinbase output total, `U=R+F-C`, `B_ann` actual announcement burns and `D` other provable destruction:

```text
Delta S = C - F - B_ann - D = R - U - B_ann - D
B_ann = sum(beta_i)
S_next = S + Delta S
```

Count each destroyed output once. Qualifying mainnet announcements burn at least 1,000,000 base units (0.01 FACT), but may burn more; under-minimum unspendable announcements still destroy value even though they do not qualify for the claim database. Do not substitute `announcement_count*minimum_burn` unless every counted output burns exactly the minimum. The spending failure is enforced by `OP_ANNOUNCE` in [`interpreter.cpp`](../src/script/interpreter.cpp); recognition is handled separately during block connection.

An exact historical reconstruction must also handle the unspendable genesis allocation, exceptional consensus removals, unclaimed rewards and reorgs consistently. Lost keys are not automatically provable burns. UTXO value, total issued value, liquid circulating supply and exchange float answer different questions.

## Dynamic equilibrium

Under full reward collection and no other destruction, expansion means `R>B_ann`, equilibrium means equality and contraction means `R<B_ann`. A continuous equilibrium count with average burn `beta` is `R/beta`; the whole count to offset issuance is `ceil(R/beta)`. Demand may fund additional bounties and announcements, but the protocol does not guarantee demand, deflation, automatic bounty price increases or equilibrium.

Evidence: [`GetBlockSubsidy` and `ConnectBlock`](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/validation.cpp), [units](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/amount.h), [Deadpool lifecycle tests](../test/functional/feature_deadpool.py). This documentation does not assert a measured present supply.

## Further reading

[Monetary knowledge](https://projectfactor.io/knowledge/monetary-policy.md) · [Accounting reference](https://projectfactor.io/docs/monetary-policy)

[Documentation index](README.md) · [Release history](factor-history.md) · [Repository knowledge index](../llms.txt)
