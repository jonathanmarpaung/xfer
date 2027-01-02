# XFER Benchmarks

Run `run_bench.py` (Python 3 stdlib only) with `xfer-bench` (deterministic `xoshiro256**` generator and 4-stage loopback profiler) to measure local transfer throughput and per-stage latency (`disk`, `cpu`, `crypto`, `net`):

```bash
python3 benchmarks/run_bench.py --bench ./build/linux-release/bin/xfer-bench --size-mib 256 --iters 3
```

You can also invoke `xfer-bench` directly:

```bash
xfer-bench --gen-file payload.bin 1024
xfer-bench --gen-tree ./tree 5000 4
xfer-bench --profile payload.bin ./out aead-only
```

Supported `--profile` modes: `transit`, `aead-only`, `none`, `fast-tcp`, `at-rest`.
