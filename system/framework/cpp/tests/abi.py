#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
"""A interface da libcomponents.so.1 so cresce (ADR-0006).

abi-1.txt guarda cada prototipo ja publicado; components.map, cada simbolo exportado.
uso: abi.py [biblioteca]   confere;  abi.py --add   acrescenta o que e novo."""
import glob, re, subprocess, sys
from pathlib import Path

root = Path(__file__).resolve().parent.parent
abi, vmap = root / "abi-1.txt", root / "components.map"

def prototypes():
    out = {}
    for h in sorted(glob.glob(str(root / "*CAPI.hpp"))):
        code = re.sub(r"//[^\n]*|/\*.*?\*/", "", Path(h).read_text(encoding="utf-8"), flags=re.S)
        code = "\n".join(l for l in code.splitlines() if not l.lstrip().startswith("#"))
        code = code.replace('extern "C" {', "")
        for stmt in code.split(";"):
            stmt = " ".join(stmt.replace("}", " ").split())
            if "(" not in stmt:
                continue
            m = re.search(r"\(\*\s*(\w+)\)", stmt) if stmt.startswith("typedef") else re.search(r"(\w+)\s*\(", stmt)
            # nomes de parametro podem mudar; tipos e ordem, nao
            head, args = stmt.split("(", 1) if not stmt.startswith("typedef") else stmt.rsplit("(", 1)
            args = ",".join(re.sub(r"\s*\b\w+$", "", a.strip()) if len(a.split()) > 1 else a.strip()
                            for a in args.rstrip(")").split(","))
            args = "" if args == "void" else args
            out[m.group(1)] = f"{head.strip()}({args})"
    return out

now = prototypes()
old = abi.read_text(encoding="utf-8").splitlines() if abi.exists() else []
if "--add" in sys.argv:
    merged = sorted(set(old) | set(now.values()))
    abi.write_text("\n".join(merged) + "\n", encoding="utf-8")
    funcs = sorted(n for n, p in now.items() if not p.startswith("typedef"))
    vmap.write_text("COMPONENTS_1 {\nglobal:\n" + "".join(f"    {f};\n" for f in funcs) + "local:\n    *;\n};\n")
    sys.exit(0)

errors = [f"sumiu ou mudou: {p}" for p in old if p not in now.values()]
errors += [f"novo e sem registro (rode abi.py --add): {p}" for p in now.values() if p not in old]
if len(sys.argv) > 1:
    nm = subprocess.run(["nm", "-D", "--defined-only", sys.argv[1]], capture_output=True, text=True, check=True).stdout
    exported = {l.split()[-1].split("@")[0] for l in nm.splitlines() if l.split()[1] != "A"}
    funcs = {n for n, p in now.items() if not p.startswith("typedef")}
    errors += [f"nao exportado: {n}" for n in sorted(funcs - exported)]
    errors += [f"exportado sem ser da interface: {n}" for n in sorted(exported - funcs)]
for e in errors:
    print("FALHOU", e)
print(f"{len(errors)} FALHOU ({len(now)} prototipos)")
sys.exit(1 if errors else 0)
