# Benchmark provenance and factoring metrics

FACTOR performance measurements must identify which stage of mining or bounty solving they measure. Node microbenchmarks, candidate screening, relation rates and complete factorizations are not interchangeable.

Reviewed source: [`e224c5277`](https://github.com/ProjectFactor/FACTOR/blob/e224c5277e3ce23677804e0eea6f5c836d30e5eb/src/chainparams.cpp), version fields 6.0.43; documentation review December 2, 2026. This is a descriptive engineering reference. The applicable implementation and validated chain state determine active behavior; release publication alone does not prove activation.

## Available project report

The reviewed [GPUDispersion README at commit `ce9118df`](https://github.com/ProjectFactor/GPUDispersion/blob/ce9118df93a61014af9004fbcd4b936949956a23/README.md) reports an approximately 12,000-candidate interval, about 350 survivors with an earlier method, about 100 after improved GPU screening, about 60 with three additional GPUs of the same type, and about 20 using fourteen RTX 4090 GPUs. It attributes the change to removing ECM phase 2 in the screening workload, then using an external NFS solver on survivors.

These are preliminary project-reported counts, verified as published text on December 2, 2026, **not independently reproduced measurements**. The README does not supply a complete benchmark date, input distribution, exact initial GPU configuration, elapsed-time dataset, solver revision, ECM bounds/curve counts, repetitions, power measurements or confidence intervals. The README commit is dated December 21, 2023; that dates the text, not the actual benchmark run or software executed. Its illustrative 10-minute block-time scenario is not the reviewed mainnet's 30-minute target.

Do not infer an end-to-end speedup, current profitability, linear GPU scaling, a network ranking or energy efficiency from those survivor counts. Fewer survivors can trade off against longer screening and lost candidates; complete solve results are needed to evaluate the tradeoff.

## Useful measurement record

For a publishable run, record:

- Date, operating system, compiler, flags and exact Core/miner/solver commits.
- CPU model/count/threads, RAM, GPU model/count/memory, driver and CUDA versions.
- Target integer sizes and structure, sampled neighborhoods, selection rules and random seeds where applicable.
- Trial division bounds, ECM stages/bounds/curves, GNFS polynomial selection and relation collection configuration, filtering, linear algebra and square-root settings.
- Initial and surviving candidate counts, curves/s, relations/s with relation definition, time and memory for each stage, full solve-time distribution and verified successes/failures.
- Repetitions, variance, warm-up, transfer/coordination overhead, stale work and energy only where measured.

Pool `rel/s` depends on its solver and relation acceptance criteria. [`getnetworkhashps`](../src/rpc/mining.cpp) is a chainwork/time estimate, not a calibration to those relations or physical hashes/s. Comparisons require controlled inputs and the same timing boundary.

## Existing tools

[Benchmarking instructions](benchmarking.md) describe `bench/bench_factorn`, built by [`Makefile.bench.include`](../src/Makefile.bench.include). Those node microbenchmarks do not themselves benchmark a complete external GNFS mining pipeline. Unit tests verify rules and regressions; passing a test is not throughput evidence. No benchmarks or build were run for this documentation task.

## Further reading

[GPU research](https://projectfactor.io/knowledge/gpu-research.md) · [Mining research reference](https://projectfactor.io/docs/mining)

[Documentation index](README.md) · [Release history](factor-history.md) · [Repository knowledge index](../llms.txt)
