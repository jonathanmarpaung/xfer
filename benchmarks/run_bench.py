#!/usr/bin/env python3
"""Cross-platform XFER v2 benchmark & profiling runner (Python 3 stdlib only)."""
import argparse, json, os, shutil, statistics, subprocess, tempfile

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bench", default="./build/linux-release/bin/xfer-bench")
    ap.add_argument("--size-mib", type=int, default=256)
    ap.add_argument("--tree-count", type=int, default=1000)
    ap.add_argument("--tree-kib", type=int, default=4)
    ap.add_argument("--iters", type=int, default=3)
    ap.add_argument("--modes", nargs="+", default=["transit", "aead-only", "none", "fast-tcp"])
    args = ap.parse_args()

    report = {"size_mib": args.size_mib, "tree": [args.tree_count, args.tree_kib], "large": {}, "small_tree": {}}
    with tempfile.TemporaryDirectory() as td:
        big = os.path.join(td, "payload.bin")
        tree = os.path.join(td, "tree")
        subprocess.check_call([args.bench, "--gen-file", big, str(args.size_mib)])
        subprocess.check_call([args.bench, "--gen-tree", tree, str(args.tree_count), str(args.tree_kib)])

        for label, src in [("large", big), ("small_tree", tree)]:
            for m in args.modes:
                runs = []
                for i in range(args.iters):
                    dst = os.path.join(td, f"out_{label}_{m}_{i}")
                    os.makedirs(dst, exist_ok=True)
                    out = subprocess.check_output([args.bench, "--profile", src, dst, m], text=True)
                    runs.append(json.loads(out.strip()))
                    shutil.rmtree(dst, ignore_errors=True)
                el = [max(r["elapsed_ms"], 1) for r in runs]
                mb = [r["bytes"] / 1048576.0 for r in runs]
                sp = [b / (e / 1000.0) for b, e in zip(mb, el)]
                report[label][m] = {
                    "median_mib_s": round(statistics.median(sp), 2),
                    "median_send_disk_ms": round(statistics.median(r["send_disk_ms"] for r in runs), 2),
                    "median_send_cpu_ms": round(statistics.median(r["send_cpu_ms"] for r in runs), 2),
                    "median_send_crypto_ms": round(statistics.median(r["send_crypto_ms"] for r in runs), 2),
                    "median_send_net_ms": round(statistics.median(r["send_net_ms"] for r in runs), 2),
                    "median_recv_disk_ms": round(statistics.median(r["recv_disk_ms"] for r in runs), 2),
                }
    print(json.dumps(report, indent=2))

if __name__ == "__main__":
    main()
