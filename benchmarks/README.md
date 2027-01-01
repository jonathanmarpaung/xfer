# XFER Benchmarks

Run `run_bench.py` (Python 3 stdlib only) with `xfer-bench` (deterministic `xoshiro256**` generator) to measure local transfer throughput:

```bash
python3 benchmarks/run_bench.py --size-mib 256 --iters 3
```
