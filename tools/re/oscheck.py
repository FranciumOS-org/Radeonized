#!/usr/bin/env python3
"""Check what the driver relies on against another macOS version's drivers.

    python3 tools/re/oscheck.py build/osdrv/<version> [...]

Each directory holds System/Library/{Extensions,KernelCollections} from that
version; the baseline is this Mac. For every one it reports:
  names    - symbol strings in src/ that the baseline kext defines, still there
  patterns - byte arrays in src/ found in a baseline binary, same match count
  code     - for each of those functions: identical, changed, or changed in the
             struct offsets it touches (addresses are masked before comparing)
It does not prove an offset we hard-code is still right: read the listed ones.
"""
import os
import re
import subprocess
import sys
from multiprocessing import Pool

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import kc_extract  # noqa: E402

KEXTS = {
    "AMDRadeonX6000": "com.apple.kext.AMDRadeonX6000",
    "AMDRadeonX6000Framebuffer": "com.apple.kext.AMDRadeonX6000Framebuffer",
    "AMDRadeonX6000HWServices": "com.apple.kext.AMDRadeonX6000HWServices",
    "AMDRadeonX6800HWLibs": "com.apple.kext.AMDRadeonX6800HWLibs",
    "AMDSupport": "com.apple.kext.AMDSupport",
    "IOAcceleratorFamily2": "com.apple.iokit.IOAcceleratorFamily2",
    "IOGraphicsFamily": "com.apple.iokit.IOGraphicsFamily",
    "IONDRVSupport": "com.apple.iokit.IONDRVSupport",
    "AppleGraphicsDeviceControl": "com.apple.AppleGraphicsDeviceControl",
    "AppleACPIPlatform": "com.apple.driver.AppleACPIPlatform",
}
BUNDLES = ["AMDRadeonX6000GLDriver", "AMDRadeonX6000MTLDriver", "AMDRadeonX6000Shared"]
OUT = os.path.join(ROOT, "build", "osdrv")


def binaries(root, tag):
    """{name: path} of thin x86_64 images for one OS tree."""
    dest = os.path.join(OUT, "bin", tag)
    os.makedirs(dest, exist_ok=True)
    found = {}
    for kc_name in ("SystemKernelExtensions.kc", "BootKernelExtensions.kc"):
        path = os.path.join(root, "System/Library/KernelCollections", kc_name)
        if not os.path.exists(path):
            continue
        kc = open(path, "rb").read()
        table = {n: off for n, _, off in kc_extract.entries(kc)}
        for short, bundle in KEXTS.items():
            if short not in found and bundle in table:
                found[short] = os.path.join(dest, short)
                with open(found[short], "wb") as f:
                    f.write(kc_extract.extract(kc, table[bundle]))
    for b in BUNDLES:
        src = os.path.join(root, f"System/Library/Extensions/{b}.bundle/Contents/MacOS/{b}")
        if os.path.exists(src):
            found[b] = os.path.join(dest, b)
            thin = subprocess.run(["lipo", "-thin", "x86_64", src, "-output", found[b]],
                                  capture_output=True)
            if thin.returncode:
                found[b] = src
    return found


def sources():
    for top, _, files in os.walk(os.path.join(ROOT, "src")):
        for f in files:
            if f.endswith((".cpp", ".c", ".h", ".hpp", ".mm")):
                yield open(os.path.join(top, f), errors="replace").read()


def wanted():
    names, pats = set(), {}
    for text in sources():
        names.update(re.findall(r'"(_[A-Za-z0-9_$.]{5,})"', text))
        text = re.sub(r"/\*.*?\*/|//[^\n]*", " ", text, flags=re.S)
        text = re.sub(r"\\\n", " ", text)
        groups = [(m.start(), m.group(1)) for m in re.finditer(r"\{([^{}]*)\}", text)]
        groups += [(m.start(), m.group(1)) for m in
                   re.finditer(r"#define\s+\w+_BYTES\s+([^\n]*)", text)]
        for pos, body in groups:
            items = [x.strip() for x in body.split(",") if x.strip()]
            if len(items) < 8 or not all(re.fullmatch(r"0x[0-9a-fA-F]{1,2}[uU]?", x) for x in items):
                continue
            raw = bytes(int(x.rstrip("uU"), 16) for x in items)
            if len(set(raw)) < 3:
                continue
            ident = re.findall(r"\b(k\w+|rb_\w+|RB_\w+)\b", text[max(0, pos - 160):pos + 20])
            pats[raw] = ident[-1] if ident else raw[:6].hex()
    return names, pats


def functions(path):
    """{symbol: normalised instruction list} of one image."""
    out = subprocess.run(["otool", "-tvV", path], capture_output=True, text=True,
                         errors="replace").stdout
    funcs, cur = {}, None
    for line in out.splitlines():
        if line.endswith(":") and not line.startswith(("0", "(", "/")):
            cur = funcs.setdefault(line[:-1], [])
        elif cur is not None:
            parts = line.split("\t", 1)
            if len(parts) < 2:
                continue
            ins = parts[1].split("##")[0].strip()
            op = ins.split()[0] if ins else ""
            if op.startswith(("call", "j")) and "*" not in ins:
                ins = op + " X"
            ins = re.sub(r"-?0x[0-9a-fA-F]+\(%rip\)|[\w$]+\(%rip\)", "X(%rip)", ins)
            ins = re.sub(r"\$0x[0-9a-fA-F]{7,}", "$X", ins)
            if not op.startswith("nop"):
                cur.append(ins)
    return funcs


def offsets(body):
    got = []
    for ins in body:
        got += re.findall(r"(-?0x[0-9a-f]+)\(%(?!rip|rsp|rbp)", ins)
    return sorted(got)


def survey(job):
    tag, root, names, pats = job
    bins = binaries(root, tag)
    syms, hits, code = {}, {}, {}
    for short, path in bins.items():
        nm = subprocess.run(["nm", "-U", "-j", path], capture_output=True, text=True).stdout
        syms[short] = set(nm.split()) & names
        data = open(path, "rb").read()
        hits[short] = {p: data.count(p) for p in pats if p in data}
        if syms[short]:
            f = functions(path)
            code[short] = {s: f[s] for s in syms[short] if s in f}
    return tag, set(bins), syms, hits, code


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    names, pats = wanted()
    jobs = [("baseline", "/", names, pats)]
    jobs += [(os.path.basename(os.path.normpath(d)), os.path.abspath(d), names, pats)
             for d in sys.argv[1:]]
    with Pool(len(jobs)) as pool:
        results = pool.map(survey, jobs)
    _, b_bins, b_syms, b_hits, b_code = results[0]
    # A signature matches a handful of places; more is a table of small numbers.
    b_hits = {k: {p: n for p, n in v.items() if n <= 16} for k, v in b_hits.items()}
    total_s = sum(len(v) for v in b_syms.values())
    total_p = sum(len(v) for v in b_hits.values())
    total_f = sum(len(v) for v in b_code.values())
    print(f"baseline: {len(b_bins)} images, {total_s} names, {total_p} patterns, {total_f} functions")
    for tag, bins, syms, hits, code in results[1:]:
        lines = [f"missing images: {sorted(b_bins - bins)}"]
        gone, badpat, same, changed, moved = [], [], 0, [], []
        for k in sorted(b_bins):
            gone += [f"{k} {s}" for s in sorted(b_syms[k] - syms.get(k, set()))]
            for p, n in b_hits[k].items():
                m = hits.get(k, {}).get(p, 0)
                if m != n:
                    badpat.append(f"{k} {pats[p]}: {n} -> {m} match(es)")
            for s, body in b_code.get(k, {}).items():
                other = code.get(k, {}).get(s)
                if other is None:
                    continue
                if other == body:
                    same += 1
                elif offsets(other) == offsets(body):
                    changed.append(f"{k} {s}")
                else:
                    moved.append(f"{k} {s}")
        summary = (f"{tag}: names {total_s - len(gone)}/{total_s}, "
                   f"patterns {total_p - len(badpat)}/{total_p}, functions identical {same}, "
                   f"changed {len(changed)}, offsets differ {len(moved)}")
        print(summary)
        lines = [summary] + lines + ["", "MISSING NAMES"] + gone + ["", "PATTERNS"] + badpat
        lines += ["", "OFFSETS DIFFER"] + moved + ["", "CHANGED, SAME OFFSETS"] + changed
        report = os.path.join(OUT, f"report-{tag}.txt")
        with open(report, "w") as f:
            f.write("\n".join(lines) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
