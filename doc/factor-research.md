# Scientific research and interpretation

FACTOR provides public mathematical challenges, independently checkable divisors and incentives for factoring work. Research opportunities must be distinguished from deployed functionality and demonstrated results.

Reviewed source: [`e224c5277`](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/chainparams.cpp), version fields 6.0.43; documentation review December 2, 2026. This is a descriptive engineering reference. The applicable implementation and validated chain state determine active behavior; release publication alone does not prove activation.

## Implemented foundation

Mining verifies a block-bound semiprime factorization using the [consensus conditions](factor-consensus.md). [IFaaS](factor-ifaas.md) funds requester-chosen integers and settles qualifying divisor claims through Deadpool. These are computational mechanisms, not evidence that every attempted mining candidate benefits an external scientific project.

The [May 27, 2022 Coinbase report](https://www.coinbase.com/blog/fact0rn-blockchain-integer-factorization-as-proof-of-work-pow) by Escanor Liones documents the original design and development grant context. The [whitepaper](https://projectfactor.io/assets/FACTOR_Whitepaper_1758657438252-BsGhNMaz.pdf) is historical research; current code can differ. Neither publication substitutes for an exact current consensus specification.

## Algorithmic and computational work

Trial division removes obvious composites from mining neighborhoods. Pollard rho is present in [`pow.cpp`](../src/pow.cpp), notably for low-difficulty generation. ECM is useful for finding relatively small factors, including candidate screening. GNFS is a general-purpose approach for sufficiently large unstructured composites; it includes polynomial selection, relation collection, filtering, sparse linear algebra and square-root stages. No one of these solvers is mandated by consensus.

[Factoring](https://github.com/ProjectFactor/factoring) and [GPUDispersion](https://github.com/ProjectFactor/GPUDispersion) expose external solver/infrastructure experiments. Candidate screening, GPU arithmetic, relation collection, scheduling and distributed execution are distinct opportunities. A speedup in one stage does not establish an equal end-to-end speedup. See [measurement provenance](factor-benchmarks.md).

## Cryptographic assurance and proposed applications

A successful factorization demonstrates a divisor of that input. Failure to solve a public bounty does not prove RSA key security, establish a lower bound on attack cost or measure all adversaries' capabilities. Input structure, participant incentives and unpublished methods affect results.

Authorized studies can use controlled public challenge sets to compare algorithms, evaluate weak constructions and investigate distributed workloads. Academic, enterprise and institutional applications are possible research directions; this checkout is not evidence of institutional adoption, government deployment, confidentiality or a service-level guarantee.

Shor-style quantum factoring is relevant to the long-term threat model, but FACTOR does not thereby become quantum-resistant, detect quantum computers or validate post-quantum security. The ASERT upper-bound circuit breaker is a software rule, not a quantum detector. Confidential/homomorphic bounty settlement was discussed as feasibility research in [v5.1.42 release notes](https://github.com/ProjectFactor/FACTOR/releases/tag/v5.1.42); this review establishes no deployed confidential settlement mechanism.

## Reproducible research practice

Publish authorized input sets, exact revisions, algorithms/parameters, hardware and accelerator counts, timing boundaries, repetitions, failures and verification procedures. Separate implementation, measurement, model and hypothesis. Bounty data and results are public; avoid publishing sensitive keys or exploitable findings. Use the [security disclosure guidance](../SECURITY.md) for vulnerabilities and [contribution guide](../CONTRIBUTING.md) for non-sensitive research changes. This review adds no new benchmark results or claims of mathematical novelty.

## Further reading

[Scientific research](https://projectfactor.io/knowledge/scientific-research.md) · [Cryptographic assurance](https://projectfactor.io/knowledge/cryptographic-sovereignty.md)

[Documentation index](README.md) · [Release history](factor-history.md) · [Repository knowledge index](../llms.txt)
