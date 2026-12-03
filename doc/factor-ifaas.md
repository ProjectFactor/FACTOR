# Integer Factorization as a Service

IFaaS is FACTOR's implemented on-chain bounty mechanism for requester-selected integer factorization. Deadpool is the protocol mechanism; Gateway and KeyBoard are user interfaces.

Reviewed source: [`e224c5277`](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/chainparams.cpp), version fields 6.0.43; documentation review December 2, 2026. This is a descriptive engineering reference. The applicable implementation and validated chain state determine active behavior; release publication alone does not prove activation.

## Participants and lifecycle

1. **Fund:** a requester chooses integer `N` and creates a bounty output. Other participants can add independent outputs for the same serialized integer; the `deadpoolid` groups them.
2. **Announce:** a solver who has a divisor commits to the solution and payout script, publishing `N` and burning FACT. The announcement withholds the factor until redemption.
3. **Claim:** after maturity and within the eligible window, the solver spends selected bounty outputs, reveals a qualifying nontrivial divisor and pays one output bound by the commitment, less transaction fees.

The [Deadpool reference](factor-deadpool.md) specifies script shapes, commitment bytes, limits and inclusive heights; the [RPC reference](factor-rpc.md) specifies construction helpers. Entry and announcement RPCs return unfunded templates, not confirmations. Funding, signing, broadcast, inclusion and finality are separate steps.

## Relationship to mining

A mining integer is derived from block data and must satisfy balanced-factor/probable-primality and offset rules. An IFaaS integer is chosen by requesters and its claim checks nontrivial divisibility, without requiring prime or equal-sized factors. It need not be a semiprime. Publishing a bounty neither mines a block nor forces miners to solve it.

Bounty value is an offered incentive, not measured computational difficulty. Solvers consider compute costs, probability of success, competition, burn, fees and the claim window. Participants may add funds voluntarily; there is no automatic bounty repricing or guarantee of a solution or payout to every solver.

## Operational and privacy limits

Targets, amounts and announcements are public; claims disclose the divisor and payout script. The commitment is not a confidential factoring service or anonymity guarantee. Only publish data you are authorized to submit. Confidential/homomorphic claim ideas mentioned in historical release discussion are research, not implemented guarantees established here.

[IFaaS utilities](https://github.com/ProjectFactor/IFaaS) are a separate repository. Its reviewed README still contains `facton-cli`, an extra `.py` in a claim example and an imprecise 672-block expiry statement. Use Core's verified rules and inspect the actual script arguments before use. This task does not edit that repository.

Source: [Deadpool RPCs](../src/rpc/deadpool.cpp), [transaction helpers](../src/deadpool/deadpool.cpp), [script execution](../src/script/interpreter.cpp). Tests: [lifecycle](../test/functional/feature_deadpool.py), [RPC](../test/functional/rpc_deadpool.py), [unit script shapes](../src/test/deadpool_tests.cpp). Mainnet's buried Deadpool height is 157,248; obtain chain-state evidence before asserting the status of a particular node.

## Further reading

[IFaaS knowledge](https://projectfactor.io/knowledge/ifaas.md) · [IFaaS reference](https://projectfactor.io/docs/ifaas)

[Documentation index](README.md) · [Release history](factor-history.md) · [Repository knowledge index](../llms.txt)
