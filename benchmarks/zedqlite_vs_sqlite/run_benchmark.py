#!/usr/bin/env python3
"""
Automated differential correctness, two-way SQLite 3 binary file interoperability,
pure-RT zero-C-shim static ELF64 linking (`ld.lld -static -nostdlib`), optional
Valgrind memcheck, and performance benchmark runner comparing pure-Zed `zedqlite`
against system C `libsqlite3`.
"""

import argparse
import hashlib
import json
import os
import re
import resource
import shutil
import stat
import statistics
import subprocess
import sys
import tempfile
from pathlib import Path

WORKLOAD_RE = re.compile(
    r"^WORKLOAD\s+(\S+)\s+ops=(\d+)\s+ms=([0-9.]+)\s+"
    r"ops_per_sec=([0-9.]+)\s+checksum=(-?\d+)$"
)

FORBIDDEN_SYM_SUBSTRS = (
    "rt_shim",
    "main_shim",
    "mcp_tty_bridge",
    "libc",
    "__libc_start_main",
    "crt1",
    "scrt1",
    "glibc",
    "dlopen",
)
FORBIDDEN_EXACT_SYMS = frozenset(
    {"malloc", "calloc", "realloc", "free", "printf", "fprintf", "puts", "exit", "_exit"}
)


def run_cmd(cmd, cwd=None, env=None, check=True, preexec_fn=None):
    res = subprocess.run(
        cmd,
        cwd=cwd,
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        preexec_fn=preexec_fn,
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


def is_valid_ar(path: Path) -> bool:
    try:
        if not path.is_file() or path.stat().st_size < 1024:
            return False
        with path.open("rb") as fh:
            return fh.read(8) == b"!<arch>\n"
    except OSError:
        return False


def is_valid_elf(path: Path) -> bool:
    try:
        if not path.is_file() or path.stat().st_size < 64:
            return False
        with path.open("rb") as fh:
            return fh.read(4) == b"\x7fELF"
    except OSError:
        return False


def resolve_zed_impl_root(bench_dir: Path, override: str) -> Path:
    if override:
        return Path(override).resolve()
    candidates = []
    env_dir = os.environ.get("ZED_IMPL_DIR", "").strip()
    if env_dir:
        candidates.append(Path(env_dir))
    candidates.append(Path.cwd())
    candidates.append(bench_dir.parents[2] / "zed-impl")
    candidates.append(Path.home() / "Work" / "zed-impl")
    for cand in candidates:
        if (cand / "scripts" / "pure_zed_rt_link_helper.py").is_file():
            return cand.resolve()
    return (Path.home() / "Work" / "zed-impl").resolve()


def archive_has_mmap_wrappers(rt_arc: Path) -> bool:
    nm_bin = shutil.which("nm") or shutil.which("llvm-nm")
    if not nm_bin:
        return False
    p = run_cmd([nm_bin, "-g", "--defined-only", str(rt_arc)], check=False)
    if p.returncode != 0:
        return False
    defs = {
        parts[2]
        for line in p.stdout.splitlines()
        if len(parts := line.split()) >= 3 and parts[1] in {"T", "W"}
    }
    return "__wrap___rt_sys_mmap" in defs and "__wrap___rt_sys_munmap" in defs


def resolve_or_build_pure_rt(
    bench_dir: Path,
    zed_impl_override: str,
    compiler: Path,
    build_dir: Path,
    rt_archive_arg: str,
    start_obj_arg: str,
):
    arc_cands = []
    st_cands = []
    if rt_archive_arg:
        arc_cands.append(Path(rt_archive_arg))
    else:
        for key in ("ZED_RT_PURE_ARCHIVE", "ZED_PURE_RT_ARCHIVE"):
            val = os.environ.get(key, "").strip()
            if val:
                arc_cands.append(Path(val))
        for base in (Path("/tmp/boot_v27_out/boot"), build_dir / "pure_rt"):
            arc_cands.extend([base / "libzed_rt_pure_full.a", base / "libzed_rt_pure.a"])

    if start_obj_arg:
        st_cands.append(Path(start_obj_arg))
    else:
        val = os.environ.get("ZED_START_OBJ", "").strip()
        if val:
            st_cands.append(Path(val))

    arc = next((p.resolve() for p in arc_cands if is_valid_ar(p)), None)
    if arc is not None:
        st_cands.extend([arc.parent / "z20a_start.o", arc.parent / "zed_start.o"])
        st = next((p.resolve() for p in st_cands if is_valid_elf(p)), None)
        if st is not None:
            return arc, st

    zed_impl_root = resolve_zed_impl_root(bench_dir, zed_impl_override)
    for base in (zed_impl_root / "lib" / "zed" / "rt",):
        for cand in (base / "libzed_rt_pure_full.a", base / "libzed_rt_pure.a"):
            if is_valid_ar(cand):
                st = next(
                    (
                        p.resolve()
                        for p in [*st_cands, cand.parent / "z20a_start.o", cand.parent / "zed_start.o"]
                        if is_valid_elf(p)
                    ),
                    None,
                )
                if st is not None:
                    return cand.resolve(), st

    helper = zed_impl_root / "scripts" / "pure_zed_rt_link_helper.py"
    if not helper.is_file():
        raise RuntimeError(f"Pure-RT link helper not found at {helper}")
    rt_out = build_dir / "pure_rt"
    rt_out.mkdir(parents=True, exist_ok=True)
    res = run_cmd(
        [
            sys.executable,
            str(helper),
            "build-rt",
            "--compiler",
            str(compiler),
            "--out-dir",
            str(rt_out),
            "--jobs",
            "4",
        ],
        cwd=zed_impl_root,
    )
    lines = [ln.strip() for ln in res.stdout.splitlines() if ln.strip()]
    if len(lines) < 2:
        raise RuntimeError(f"Unexpected build-rt output:\n{res.stdout}\n{res.stderr}")
    return Path(lines[-2]).resolve(), Path(lines[-1]).resolve()


def normalize_entry_symbols(obj_path: Path):
    nm_bin = shutil.which("nm") or shutil.which("llvm-nm")
    oc_bin = shutil.which("objcopy") or shutil.which("llvm-objcopy")
    if not nm_bin or not oc_bin:
        return
    p = run_cmd([nm_bin, "-g", "--defined-only", str(obj_path)], check=False)
    if p.returncode != 0:
        return
    defs = {
        parts[2]
        for line in p.stdout.splitlines()
        if len(parts := line.split()) >= 3 and parts[1] in {"T", "D", "R", "B", "W"}
    }
    if "zed$entry$zed_main" in defs and "zed_main" not in defs:
        run_cmd([oc_bin, "--redefine-sym", "zed$entry$zed_main=zed_main", str(obj_path)])


def audit_pure_static_elf(exe_path: Path, mmap_wrapped: bool):
    dyn = run_cmd(["readelf", "-d", str(exe_path)], check=False).stdout
    ph = run_cmd(["readelf", "-l", str(exe_path)], check=False).stdout
    nmu = run_cmd(["nm", "-u", str(exe_path)], check=False).stdout.strip()
    nm_all = run_cmd(["nm", str(exe_path)], check=False).stdout
    needed = [ln for ln in dyn.splitlines() if "NEEDED" in ln]
    interp = [ln for ln in ph.splitlines() if "INTERP" in ln]
    undefs = [ln for ln in nmu.splitlines() if ln.strip()]
    forbidden = []
    syms = set()
    for ln in nm_all.splitlines():
        parts = ln.split()
        if len(parts) >= 3:
            sym = parts[2]
            syms.add(sym)
            if sym in FORBIDDEN_EXACT_SYMS or any(s in sym for s in FORBIDDEN_SYM_SUBSTRS):
                forbidden.append(sym)
    if needed or interp or undefs or forbidden:
        raise RuntimeError(
            f"Pure-RT static ELF audit failed for {exe_path}: "
            f"NEEDED={len(needed)} PT_INTERP={len(interp)} "
            f"undefs={len(undefs)} forbidden={forbidden[:10]}"
        )
    has_wrap = "__wrap___rt_sys_mmap" in syms and "__wrap___rt_sys_munmap" in syms
    if mmap_wrapped and not has_wrap:
        raise RuntimeError(f"Expected wrapped mmap/munmap symbols missing in {exe_path}")
    return {
        "bytes": exe_path.stat().st_size,
        "needed": 0,
        "pt_interp": 0,
        "undefs": 0,
        "forbidden_syms": 0,
        "mmap_wrapped": has_wrap,
    }


def build_binaries(
    bench_dir: Path,
    libzed_root: Path,
    zed_impl_override: str,
    compiler: Path,
    build_dir: Path,
    rt_archive_arg: str,
    start_obj_arg: str,
):
    build_dir.mkdir(parents=True, exist_ok=True)
    c_bin = build_dir / "sqlite_bench"
    zed_bin = build_dir / "zedqlite_bench_pure"

    print("[1/5] Compiling C reference driver against system libsqlite3...")
    run_cmd(
        [
            "gcc",
            "-O3",
            "-ffp-contract=off",
            str(bench_dir / "c" / "main.c"),
            "-lsqlite3",
            "-lm",
            "-o",
            str(c_bin),
        ]
    )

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

    print(
        f"[2/5] Dual-checking and linking pure-RT static ELF (`ld.lld -static -nostdlib`) "
        f"with {compiler}..."
    )
    emit_env = {k: v for k, v in os.environ.items() if k != "ZED_S1_VERIFY_LIVE_ZERO"}
    stage2 = Path("/tmp/stage2_latest")
    if stage2.exists():
        run_cmd([str(stage2), "check", str(stage_dir / "main.zed")], cwd=stage_dir, env=emit_env)
    run_cmd([str(compiler), "check", str(stage_dir / "main.zed")], cwd=stage_dir, env=emit_env)

    obj_path = build_dir / "zedqlite_bench.o"
    run_cmd(
        [str(compiler), "emit-obj", str(stage_dir / "main.zed"), str(obj_path)],
        cwd=stage_dir,
        env=emit_env,
    )
    normalize_entry_symbols(obj_path)

    rt_arc, start_obj = resolve_or_build_pure_rt(
        bench_dir, zed_impl_override, compiler, build_dir, rt_archive_arg, start_obj_arg
    )
    ld_bin = shutil.which("ld.lld") or shutil.which("ld")
    if not ld_bin:
        raise RuntimeError("Missing static ELF linker (`ld.lld` or `ld`)")
    wrap_mmap = archive_has_mmap_wrappers(rt_arc)
    ld_cmd = [
        ld_bin,
        "-static",
        "-nostdlib",
        "--build-id=none",
        "-e",
        "_start",
    ]
    if wrap_mmap:
        ld_cmd.extend(["--wrap=__rt_sys_mmap", "--wrap=__rt_sys_munmap"])
    ld_cmd.extend(
        [
            str(start_obj),
            str(obj_path),
            "--start-group",
            str(rt_arc),
            "--end-group",
            "-o",
            str(zed_bin),
        ]
    )
    run_cmd(ld_cmd)
    zed_bin.chmod(zed_bin.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    elf_audit = audit_pure_static_elf(zed_bin, wrap_mmap)
    print(
        f"  PASS: pure-RT static ELF ({elf_audit['bytes']}B, NEEDED=0, PT_INTERP=0, "
        f"undefs=0, forbidden=0, mmap_wrap={elf_audit['mmap_wrapped']})"
    )
    return c_bin, zed_bin, elf_audit


def resolve_libzed_root(bench_dir: Path, override: str) -> Path:
    if override:
        return Path(override)
    candidates = []
    env_dir = os.environ.get("ZED_LIBZED_DIR", "").strip()
    if env_dir:
        candidates.append(Path(env_dir))
    candidates.append(bench_dir.parents[2] / "libzed")
    git_res = run_cmd(["git", "-C", str(bench_dir), "rev-parse", "--git-common-dir"], check=False)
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


def run_valgrind_suite(c_bin: Path, zed_bin: Path, strict_env: dict, vg_n: int):
    vg_bin = shutil.which("valgrind")
    if not vg_bin:
        raise RuntimeError("`valgrind` not found on PATH")

    def disable_core():
        resource.setrlimit(resource.RLIMIT_CORE, (0, 0))

    print(f"[VG] Running Valgrind memcheck (0 errors / 0 leaks, bench N={vg_n})...")
    with tempfile.TemporaryDirectory(prefix="zedqlite_vg_") as td:
        tdp = Path(td)
        zdb = tdp / "vg_zed.sqlite"
        cdb = tdp / "vg_c.sqlite"
        run_cmd([str(c_bin), "--interop-write", str(cdb)])
        cases = [
            ("correctness", [str(zed_bin), "--correctness"]),
            ("interop_write", [str(zed_bin), "--interop-write", str(zdb)]),
            ("interop_read_zed", [str(zed_bin), "--interop-read", str(zdb)]),
            ("interop_read_c", [str(zed_bin), "--interop-read", str(cdb)]),
            ("bench", [str(zed_bin), "--bench", str(vg_n)]),
        ]
        results = {}
        for name, cmd in cases:
            vg_cmd = [
                vg_bin,
                "--tool=memcheck",
                "--leak-check=full",
                "--show-leak-kinds=all",
                "--track-origins=yes",
                "--error-exitcode=99",
                *cmd,
            ]
            res = run_cmd(vg_cmd, cwd=td, env=strict_env, check=False, preexec_fn=disable_core)
            vgcores = list(tdp.glob("vgcore*"))
            leak_ok = "in use at exit: 0 bytes in 0 blocks" in res.stderr
            if res.returncode != 0 or vgcores or "ERROR SUMMARY: 0 errors" not in res.stderr or not leak_ok:
                raise RuntimeError(
                    f"Valgrind failed on {name} (rc={res.returncode}, vgcores={len(vgcores)}):\n"
                    f"{res.stderr[-2000:]}"
                )
            results[name] = {"rc": 0, "errors": 0, "leaks": 0, "vgcores": 0}
            print(f"  PASS: valgrind {name} (0 errors, 0 leaks, 0 vgcores)")
        return results


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--n", type=int, default=2000, help="Row count N for benchmark workloads")
    ap.add_argument("--warmup", type=int, default=1, help="Warmup runs per engine")
    ap.add_argument("--samples", type=int, default=5, help="Measured runs per engine")
    ap.add_argument("--compiler", default="/tmp/s1_v25", help="Zed compiler path")
    ap.add_argument("--libzed-root", default="", help="Override libzed repository root")
    ap.add_argument("--zed-impl-root", default="", help="Override zed-impl repository root")
    ap.add_argument("--rt-archive", default="", help="Prebuilt libzed_rt_pure_full.a path")
    ap.add_argument("--start-obj", default="", help="Prebuilt z20a_start.o path")
    ap.add_argument("--valgrind", action="store_true", help="Run Valgrind memcheck verification")
    ap.add_argument("--valgrind-n", type=int, default=200, help="Row count N for Valgrind bench")
    ap.add_argument("--build-dir", default="/tmp/zedqlite_build", help="Scratch build directory")
    ap.add_argument("--json-out", default="/tmp/zedqlite_vs_sqlite_report.json")
    ap.add_argument("--md-out", default="/tmp/zedqlite_vs_sqlite_report.md")
    args = ap.parse_args()

    bench_dir = Path(__file__).resolve().parent
    libzed_root = resolve_libzed_root(bench_dir, args.libzed_root)

    build_dir = Path(args.build_dir)
    c_bin, zed_bin, elf_audit = build_binaries(
        bench_dir,
        libzed_root,
        args.zed_impl_root,
        Path(args.compiler),
        build_dir,
        args.rt_archive,
        args.start_obj,
    )

    strict_env = dict(os.environ)
    strict_env["ZED_S1_VERIFY_LIVE_ZERO"] = "1"
    strict_env["ZED_RT_STRICT"] = "1"
    bench_env = dict(strict_env)

    sqlite_ver = run_cmd(["sqlite3", "--version"]).stdout.strip()

    print("[3/5] Running differential correctness suite (bit-identical SHA-256 + 0 Perceus leaks)...")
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
                print(
                    f"FIRST DIFF AT LINE {idx + 1}:\n  libsqlite3: {cl}\n  zedqlite  : {zl}",
                    file=sys.stderr,
                )
                break
        raise RuntimeError(f"Correctness SHA-256 mismatch! c={c_sha} zed={z_sha}")
    corr_rows = len(c_corr.stdout.splitlines())
    print(f"  PASS: bit-identical correctness output ({corr_rows} rows, SHA-256={c_sha})")

    print("[4/5] Verifying two-way .sqlite binary file interoperability...")
    with tempfile.TemporaryDirectory(prefix="zedqlite_interop_") as tmpd:
        zed_db_file = Path(tmpd) / "from_zedqlite.sqlite"
        c_db_file = Path(tmpd) / "from_libsqlite3.sqlite"

        run_cmd([str(zed_bin), "--interop-write", str(zed_db_file)], env=strict_env)
        cli_ic = run_cmd(
            [
                "sqlite3",
                "-batch",
                "-init",
                "/dev/null",
                "-noheader",
                "-list",
                str(zed_db_file),
                "PRAGMA integrity_check;",
            ]
        ).stdout.strip()
        if cli_ic != "ok":
            raise RuntimeError(f"sqlite3 CLI integrity_check failed on zedqlite file: {cli_ic}")
        c_reads_z = run_cmd([str(c_bin), "--interop-read", str(zed_db_file)]).stdout
        z_reads_z = run_cmd([str(zed_bin), "--interop-read", str(zed_db_file)], env=strict_env).stdout
        if sha256_text(c_reads_z) != sha256_text(z_reads_z):
            raise RuntimeError(
                "Direction A interop query mismatch!\nC:\n" + c_reads_z + "\nZed:\n" + z_reads_z
            )

        run_cmd([str(c_bin), "--interop-write", str(c_db_file)])
        c_reads_c = run_cmd([str(c_bin), "--interop-read", str(c_db_file)]).stdout
        z_reads_c = run_cmd([str(zed_bin), "--interop-read", str(c_db_file)], env=strict_env).stdout
        if sha256_text(c_reads_c) != sha256_text(z_reads_c):
            raise RuntimeError(
                "Direction B interop query mismatch!\nC:\n" + c_reads_c + "\nZed:\n" + z_reads_c
            )

        interop_sha = sha256_text(c_reads_z)
        if interop_sha != sha256_text(c_reads_c):
            raise RuntimeError("Cross-direction interop digest mismatch!")
        zed_file_bytes = zed_db_file.stat().st_size
        c_file_bytes = c_db_file.stat().st_size

    print(
        f"  PASS: two-way .sqlite interop verified! sqlite3 PRAGMA integrity_check == '{cli_ic}', "
        f"SHA-256={interop_sha} (zedqlite={zed_file_bytes}B, libsqlite3={c_file_bytes}B)"
    )

    vg_results = None
    if args.valgrind:
        vg_results = run_valgrind_suite(c_bin, zed_bin, strict_env, args.valgrind_n)

    print(
        f"[5/5] Running performance benchmarks "
        f"(N={args.n}, warmup={args.warmup}, samples={args.samples})..."
    )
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
        summary.append(
            {
                "workload": wk,
                "ops": ops,
                "checksum": c_samples[0][wk]["checksum"],
                "checksum_match": True,
                "libsqlite3_ms": round(c_ms, 3),
                "zedqlite_ms": round(z_ms, 3),
                "libsqlite3_ops_per_sec": round(c_ops, 1),
                "zedqlite_ops_per_sec": round(z_ops, 1),
                "zedqlite_over_libsqlite3_ratio": round(ratio, 2),
            }
        )

    report = {
        "sqlite3_version": sqlite_ver,
        "compiler": str(args.compiler),
        "link_mode": "ld.lld -static -nostdlib (pure-RT zero-C-shim)",
        "elf_audit": elf_audit,
        "n": args.n,
        "warmup": args.warmup,
        "samples": args.samples,
        "correctness": {
            "pass": True,
            "sha256": c_sha,
            "rows": corr_rows,
            "perceus_leaks": 0,
        },
        "interop": {
            "pass": True,
            "sqlite3_cli_integrity_check": cli_ic,
            "sha256": interop_sha,
            "zedqlite_file_bytes": zed_file_bytes,
            "libsqlite3_file_bytes": c_file_bytes,
        },
        "valgrind": vg_results,
        "benchmarks": summary,
    }

    Path(args.json_out).write_text(json.dumps(report, indent=2) + "\n")

    md = [
        "# `zedqlite` vs System `libsqlite3` Differential Correctness & Performance Report",
        "",
        f"- **System SQLite**: `{sqlite_ver}`",
        f"- **Zed Compiler**: `{args.compiler}` (pure-RT `ld.lld -static -nostdlib`, "
        "`--wrap=__rt_sys_mmap --wrap=__rt_sys_munmap`, "
        "`ZED_S1_VERIFY_LIVE_ZERO=1 ZED_RT_STRICT=1`, `0` Perceus leaks)",
        f"- **ELF Hygiene**: `{elf_audit['bytes']} B`, `NEEDED=0`, `PT_INTERP=0`, "
        f"`undefs=0`, `forbidden_syms=0`, `mmap_wrapped={elf_audit['mmap_wrapped']}`",
        f"- **Benchmark Scale**: `N = {args.n}` ({args.warmup} warmup, median of {args.samples} samples)",
        f"- **Differential Correctness**: **PASS** (bit-identical SHA-256 `{c_sha}`, "
        f"{corr_rows} canonical rows)",
        f"- **Two-Way `.sqlite` Binary Interop**: **PASS** (`sqlite3 PRAGMA integrity_check` == "
        f"`{cli_ic}`, SHA-256 `{interop_sha}`, `zedqlite`={zed_file_bytes}B, "
        f"`libsqlite3`={c_file_bytes}B)",
    ]
    if vg_results is not None:
        vg_names = ", ".join(vg_results.keys())
        md.append(
            f"- **Valgrind Memcheck** (`N={args.valgrind_n}`): **PASS** "
            f"({len(vg_results)}/{len(vg_results)} suites `0` errors / `0` leaks / `0` vgcores: "
            f"`{vg_names}`)"
        )
    md.extend(
        [
            "",
            "| Workload | Ops | `libsqlite3` (ms) | `zedqlite` (ms) | `libsqlite3` (ops/s) | "
            "`zedqlite` (ops/s) | Ratio | Checksum Parity |",
            "|---|---:|---:|---:|---:|---:|---:|:---:|",
        ]
    )
    for row in summary:
        md.append(
            f"| `{row['workload']}` | {row['ops']} | {row['libsqlite3_ms']:.3f} | "
            f"{row['zedqlite_ms']:.3f} | {row['libsqlite3_ops_per_sec']:,.1f} | "
            f"{row['zedqlite_ops_per_sec']:,.1f} | "
            f"{row['zedqlite_over_libsqlite3_ratio']:.2f}x | `{row['checksum']}` (MATCH) |"
        )
    md_text = "\n".join(md) + "\n"
    Path(args.md_out).write_text(md_text)
    print("\n" + md_text)


if __name__ == "__main__":
    main()
