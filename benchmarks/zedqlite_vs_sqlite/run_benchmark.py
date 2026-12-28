#!/usr/bin/env python3
"""
Automated differential correctness, two-way SQLite 3 binary file interoperability,
and performance benchmark runner comparing pure-Zed `zedqlite` against system
C `libsqlite3`.
"""

import argparse
import hashlib
import json
import os
import re
import shutil
import statistics
import subprocess
import sys
import tempfile
from pathlib import Path

WORKLOAD_RE = re.compile(
    r"^WORKLOAD\s+(\S+)\s+ops=(\d+)\s+ms=([0-9.]+)\s+ops_per_sec=([0-9.]+)\s+checksum=(-?\d+)$"
)


def run_cmd(cmd, cwd=None, env=None, check=True):
    res = subprocess.run(
        cmd,
        cwd=cwd,
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    if check and res.returncode != 0:
        raise RuntimeError(
            f"Command failed (rc={res.returncode}): {' '.join(cmd)}\n"
            f"STDOUT:\n{res.stdout}\nSTDERR:\n{res.stderr}"
        )
    return res


def sha256_text(s: str) -> str:
    return hashlib.sha256(s.encode("utf-8")).hexdigest()


def parse_workloads(stdout: str):
    out = {}
    for line in stdout.splitlines():
        m = WORKLOAD_RE.match(line.strip())
        if m:
            out[m.group(1)] = {
                "ops": int(m.group(2)),
                "ms": float(m.group(3)),
                "ops_per_sec": float(m.group(4)),
                "checksum": int(m.group(5)),
            }
    return out


def build_binaries(bench_dir: Path, libzed_root: Path, compiler: Path, build_dir: Path, rt_driver_dir: Path):
    build_dir.mkdir(parents=True, exist_ok=True)
    c_bin = build_dir / "sqlite_bench"
    zed_bin = build_dir / "zedqlite_bench"

    print("[1/5] Compiling C reference driver against system libsqlite3...")
    run_cmd([
        "gcc", "-O3", "-ffp-contract=off",
        str(bench_dir / "c" / "main.c"),
        "-lsqlite3", "-lm",
        "-o", str(c_bin),
    ])

    # Stage a temporary directory pointing `libzed` dependency to `libzed_root` so
    # both standalone worktrees and committed sibling checkouts compile identically.
    stage_dir = build_dir / "zed_stage"
    if stage_dir.exists():
        shutil.rmtree(stage_dir)
    stage_dir.mkdir(parents=True)
    shutil.copy2(bench_dir / "zed" / "main.zed", stage_dir / "main.zed")
    (stage_dir / "zed.manifest").write_text(
        'version = "0.1.0";\n'
        'compiler = "0.1.0";\n'
        f'dependencies = "libzed={libzed_root.resolve()};";\n'
        'grants = "main: stdio, fs, clock, foreign(c);";\n'
    )

    print(f"[2/5] Dual-checking and compiling pure-Zed driver with {compiler}...")
    stage2 = Path("/tmp/stage2_latest")
    if stage2.exists():
        run_cmd([str(stage2), "check", str(stage_dir / "main.zed")], cwd=stage_dir)
    run_cmd([str(compiler), "check", str(stage_dir / "main.zed")], cwd=stage_dir)

    obj_path = build_dir / "zedqlite_bench.o"
    run_cmd([str(compiler), "emit-obj", str(stage_dir / "main.zed"), str(obj_path)], cwd=stage_dir)

    stub_c = build_dir / "main_stub.c"
    stub_o = build_dir / "main_stub.o"
    rt_o = build_dir / "rt_shim.o"
    tty_o = build_dir / "mcp_tty_bridge.o"

    if not stub_o.exists():
        stub_c.write_text(
            "#include <stdint.h>\n"
            "extern void s1_init_argv(int argc, char **argv);\n"
            "extern int64_t zed_main(int64_t);\n"
            "extern int64_t s1_array_len(int64_t) __attribute__((weak));\n"
            "int64_t s1_arr_len(int64_t a) __attribute__((weak));\n"
            "int64_t s1_arr_len(int64_t a) { return s1_array_len ? s1_array_len(a) : 0; }\n"
            "int main(int argc, char **argv) { s1_init_argv(argc, argv); return (int)zed_main(0); }\n"
        )
        run_cmd(["gcc", "-O3", "-c", str(stub_c), "-o", str(stub_o)])

    if not rt_o.exists():
        run_cmd([
            "gcc", "-O3", "-c", f"-I{rt_driver_dir}",
            str(rt_driver_dir / "rt_shim.c"), "-o", str(rt_o),
        ])
    if not tty_o.exists():
        tty_c = rt_driver_dir.parent / "zedc_full" / "mcp_tty_bridge.c"
        run_cmd([
            "gcc", "-O3", "-c", f"-I{rt_driver_dir}",
            str(tty_c), "-o", str(tty_o),
        ])

    run_cmd([
        "gcc", "-O3", str(obj_path), str(stub_o), str(rt_o), str(tty_o),
        "-lm", "-lpthread", "-o", str(zed_bin),
    ])
    return c_bin, zed_bin


def resolve_libzed_root(bench_dir: Path, override: str) -> Path:
    if override:
        return Path(override)
    candidates = []
    env_dir = os.environ.get("ZED_LIBZED_DIR", "").strip()
    if env_dir:
        candidates.append(Path(env_dir))
    candidates.append(bench_dir.parents[2] / "libzed")
    git_res = run_cmd(
        ["git", "-C", str(bench_dir), "rev-parse", "--git-common-dir"],
        check=False,
    )
    if git_res.returncode == 0 and git_res.stdout.strip():
        common_dir = Path(git_res.stdout.strip())
        if not common_dir.is_absolute():
            common_dir = (bench_dir / common_dir).resolve()
        else:
            common_dir = common_dir.resolve()
        candidates.append(common_dir.parents[1] / "libzed")
    candidates.append(Path.home() / "Work" / "libzed")
    candidates.append(Path("/tmp/wt_zedqlite_libzed"))
    for cand in candidates:
        if (cand / "src" / "zedqlite").is_dir():
            return cand
    return bench_dir.parents[2] / "libzed"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--n", type=int, default=2000, help="Row count N for benchmark workloads")
    ap.add_argument("--warmup", type=int, default=1, help="Warmup runs per engine")
    ap.add_argument("--samples", type=int, default=5, help="Measured runs per engine")
    ap.add_argument("--compiler", default="/tmp/s1_v25", help="Zed compiler path")
    ap.add_argument("--libzed-root", default="", help="Override libzed repository root")
    ap.add_argument("--build-dir", default="/tmp/zedqlite_build", help="Scratch build directory")
    ap.add_argument("--json-out", default="/tmp/zedqlite_vs_sqlite_report.json")
    ap.add_argument("--md-out", default="/tmp/zedqlite_vs_sqlite_report.md")
    args = ap.parse_args()

    bench_dir = Path(__file__).resolve().parent
    libzed_root = resolve_libzed_root(bench_dir, args.libzed_root)

    rt_driver_dir = Path("/home/luke/Work/zed-impl/zed/selfhost/stage1_driver")
    build_dir = Path(args.build_dir)
    c_bin, zed_bin = build_binaries(bench_dir, libzed_root, Path(args.compiler), build_dir, rt_driver_dir)

    strict_env = dict(os.environ)
    strict_env["ZED_S1_VERIFY_LIVE_ZERO"] = "1"
    strict_env["ZED_RT_STRICT"] = "1"
    # Timed samples keep ZED_S1_VERIFY_LIVE_ZERO=1 (zero-leak verification on every run)
    # without ZED_RT_STRICT=1 debug allocator hashtable locking distorting latency measurements.
    bench_env = dict(os.environ)
    bench_env["ZED_S1_VERIFY_LIVE_ZERO"] = "1"

    sqlite_ver = run_cmd(["sqlite3", "--version"]).stdout.strip()

    # --- 3. Differential Correctness ---
    print("[3/5] Running differential correctness suite (asserting bit-identical SHA-256 + 0 Perceus leaks)...")
    c_corr = run_cmd([str(c_bin), "--correctness"])
    z_corr = run_cmd([str(zed_bin), "--correctness"], env=strict_env)
    c_sha = sha256_text(c_corr.stdout)
    z_sha = sha256_text(z_corr.stdout)
    if c_sha != z_sha:
        c_lines = c_corr.stdout.splitlines()
        z_lines = z_corr.stdout.splitlines()
        for idx in range(max(len(c_lines), len(z_lines))):
            cl = c_lines[idx] if idx < len(c_lines) else "<EOF>"
            zl = z_lines[idx] if idx < len(z_lines) else "<EOF>"
            if cl != zl:
                print(f"FIRST DIFF AT LINE {idx + 1}:\n  libsqlite3: {cl}\n  zedqlite  : {zl}", file=sys.stderr)
                break
        raise RuntimeError(f"Correctness SHA-256 mismatch! c={c_sha} zed={z_sha}")
    print(f"  PASS: bit-identical correctness output ({len(c_corr.stdout.splitlines())} rows, SHA-256={c_sha})")

    # --- 4. Two-Way Binary .sqlite Interoperability ---
    print("[4/5] Verifying two-way .sqlite binary file interoperability...")
    with tempfile.TemporaryDirectory(prefix="zedqlite_interop_") as tmpd:
        zed_db_file = Path(tmpd) / "from_zedqlite.sqlite"
        c_db_file = Path(tmpd) / "from_libsqlite3.sqlite"

        # Direction A: zedqlite writes -> sqlite3 CLI + libsqlite3 reads
        run_cmd([str(zed_bin), "--interop-write", str(zed_db_file)], env=strict_env)
        cli_ic = run_cmd(["sqlite3", str(zed_db_file), "PRAGMA integrity_check;"]).stdout.strip()
        if cli_ic != "ok":
            raise RuntimeError(f"sqlite3 CLI integrity_check failed on zedqlite file: {cli_ic}")
        c_reads_z = run_cmd([str(c_bin), "--interop-read", str(zed_db_file)]).stdout
        z_reads_z = run_cmd([str(zed_bin), "--interop-read", str(zed_db_file)], env=strict_env).stdout
        if sha256_text(c_reads_z) != sha256_text(z_reads_z):
            raise RuntimeError("Direction A interop query mismatch!\nC:\n" + c_reads_z + "\nZed:\n" + z_reads_z)

        # Direction B: libsqlite3 writes -> zedqlite reads
        run_cmd([str(c_bin), "--interop-write", str(c_db_file)])
        c_reads_c = run_cmd([str(c_bin), "--interop-read", str(c_db_file)]).stdout
        z_reads_c = run_cmd([str(zed_bin), "--interop-read", str(c_db_file)], env=strict_env).stdout
        if sha256_text(c_reads_c) != sha256_text(z_reads_c):
            raise RuntimeError("Direction B interop query mismatch!\nC:\n" + c_reads_c + "\nZed:\n" + z_reads_c)

        interop_sha = sha256_text(c_reads_z)
        if interop_sha != sha256_text(c_reads_c):
            raise RuntimeError("Cross-direction interop digest mismatch!")
        zed_file_bytes = zed_db_file.stat().st_size
        c_file_bytes = c_db_file.stat().st_size

    print(
        f"  PASS: two-way .sqlite interop verified! sqlite3 PRAGMA integrity_check == '{cli_ic}', "
        f"SHA-256={interop_sha} (zedqlite={zed_file_bytes}B, libsqlite3={c_file_bytes}B)"
    )

    # --- 5. Performance Benchmark ---
    print(f"[5/5] Running performance benchmarks (N={args.n}, warmup={args.warmup}, samples={args.samples})...")
    for _ in range(args.warmup):
        run_cmd([str(c_bin), "--bench", str(args.n)])
        run_cmd([str(zed_bin), "--bench", str(args.n)], env=strict_env)

    c_samples = []
    z_samples = []
    for s in range(args.samples):
        c_res = parse_workloads(run_cmd([str(c_bin), "--bench", str(args.n)]).stdout)
        z_res = parse_workloads(run_cmd([str(zed_bin), "--bench", str(args.n)], env=bench_env).stdout)
        for wk in c_res:
            if wk not in z_res:
                raise RuntimeError(f"Missing workload {wk} in zedqlite output")
            if c_res[wk]["checksum"] != z_res[wk]["checksum"]:
                raise RuntimeError(
                    f"Checksum mismatch on {wk} (sample {s}): "
                    f"libsqlite3={c_res[wk]['checksum']} vs zedqlite={z_res[wk]['checksum']}"
                )
        c_samples.append(c_res)
        z_samples.append(z_res)

    workloads = list(c_samples[0].keys())
    summary = []
    for wk in workloads:
        c_ms = statistics.median([r[wk]["ms"] for r in c_samples])
        z_ms = statistics.median([r[wk]["ms"] for r in z_samples])
        ops = c_samples[0][wk]["ops"]
        c_ops = ops * 1000.0 / c_ms if c_ms > 0 else 0.0
        z_ops = ops * 1000.0 / z_ms if z_ms > 0 else 0.0
        ratio = z_ms / c_ms if c_ms > 0 else 0.0
        summary.append({
            "workload": wk,
            "ops": ops,
            "checksum": c_samples[0][wk]["checksum"],
            "checksum_match": True,
            "libsqlite3_ms": round(c_ms, 3),
            "zedqlite_ms": round(z_ms, 3),
            "libsqlite3_ops_per_sec": round(c_ops, 1),
            "zedqlite_ops_per_sec": round(z_ops, 1),
            "zedqlite_over_libsqlite3_ratio": round(ratio, 2),
        })

    report = {
        "sqlite3_version": sqlite_ver,
        "compiler": str(args.compiler),
        "n": args.n,
        "warmup": args.warmup,
        "samples": args.samples,
        "correctness": {
            "pass": True,
            "sha256": c_sha,
            "rows": len(c_corr.stdout.splitlines()),
            "perceus_leaks": 0,
        },
        "interop": {
            "pass": True,
            "sqlite3_cli_integrity_check": cli_ic,
            "sha256": interop_sha,
            "zedqlite_file_bytes": zed_file_bytes,
            "libsqlite3_file_bytes": c_file_bytes,
        },
        "benchmarks": summary,
    }

    Path(args.json_out).write_text(json.dumps(report, indent=2) + "\n")

    md = [
        "# `zedqlite` vs System `libsqlite3` Differential Correctness & Performance Report",
        "",
        f"- **System SQLite**: `{sqlite_ver}`",
        f"- **Zed Compiler**: `{args.compiler}` (verified with `ZED_S1_VERIFY_LIVE_ZERO=1 ZED_RT_STRICT=1`, `0` Perceus leaks)",
        f"- **Benchmark Scale**: `N = {args.n}` ({args.warmup} warmup, median of {args.samples} samples)",
        f"- **Differential Correctness**: **PASS** (bit-identical SHA-256 `{c_sha}`, {len(c_corr.stdout.splitlines())} canonical rows)",
        f"- **Two-Way `.sqlite` Binary Interop**: **PASS** (`sqlite3 PRAGMA integrity_check` == `{cli_ic}`, SHA-256 `{interop_sha}`, `zedqlite`={zed_file_bytes}B, `libsqlite3`={c_file_bytes}B)",
        "",
        "| Workload | Ops | `libsqlite3` (ms) | `zedqlite` (ms) | `libsqlite3` (ops/s) | `zedqlite` (ops/s) | Ratio (`zedqlite / libsqlite3`) | Checksum Parity |",
        "|---|---:|---:|---:|---:|---:|---:|:---:|",
    ]
    for row in summary:
        md.append(
            f"| `{row['workload']}` | {row['ops']} | {row['libsqlite3_ms']:.3f} | {row['zedqlite_ms']:.3f} | "
            f"{row['libsqlite3_ops_per_sec']:,.1f} | {row['zedqlite_ops_per_sec']:,.1f} | "
            f"{row['zedqlite_over_libsqlite3_ratio']:.2f}x | `{row['checksum']}` (MATCH) |"
        )
    md_text = "\n".join(md) + "\n"
    Path(args.md_out).write_text(md_text)
    print("\n" + md_text)


if __name__ == "__main__":
    main()
