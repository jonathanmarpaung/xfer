#!/usr/bin/env python3
"""Cross-platform XFER benchmark runner (Python 3 stdlib only)."""
import argparse, json, os, statistics, subprocess, tempfile, time

def run_xfer(cli, src, dst, port, extra):
    recv = subprocess.Popen([cli, "recv", dst, "--port", str(port), "--quiet"] + extra, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    time.sleep(0.3)
    t0 = time.perf_counter()
    send = subprocess.run([cli, "send", src, "--to", f"127.0.0.1:{port}", "--yes-sas", "--quiet"] + extra, capture_output=True, text=True)
    dt = time.perf_counter() - t0
    recv.wait(timeout=10)
    if send.returncode != 0 or recv.returncode != 0:
        raise RuntimeError(f"send rc={send.returncode} {send.stderr}")
    return dt

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cli", default="./build/linux-release/bin/xfer-cli")
    ap.add_argument("--bench", default="./build/linux-release/bin/xfer-bench")
    ap.add_argument("--size-mib", type=int, default=256)
    ap.add_argument("--iters", type=int, default=3)
    args = ap.parse_args()
    with tempfile.TemporaryDirectory() as td:
        src = os.path.join(td, "payload.bin")
        subprocess.check_call([args.bench, "--gen-file", src, str(args.size_mib)])
        modes = [("transit", ["--crypto", "transit"]), ("none", ["--crypto", "none"]), ("fast-tcp", ["--crypto", "none", "--no-lz4", "--fast-tcp"])]
        out = {}
        for nm, fl in modes:
            sp = []
            for i in range(args.iters):
                dst = os.path.join(td, f"out_{nm}_{i}"); os.makedirs(dst, exist_ok=True)
                sp.append(args.size_mib / run_xfer(args.cli, src, dst, 48100 + i, fl))
            out[nm] = {"median_mib_s": round(statistics.median(sp), 2), "min_mib_s": round(min(sp), 2), "max_mib_s": round(max(sp), 2)}
        print(json.dumps({"size_mib": args.size_mib, "results": out}, indent=2))

if __name__ == "__main__":
    main()
