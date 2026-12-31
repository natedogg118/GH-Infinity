#!/usr/bin/env python3
"""where.py <symbols> <report>: names the functions of a problem report (docs/PS5.md, "Problem reports").

<symbols>  the build's linked program with its symbols, ps5-link/link/llvm-pie.elf, or that file as .gz. Keep it private.
<report>   a file with the report's text, "-" for standard input, or addresses in hex digits.

Only the lines "crash:" and "stack:" and a title "... at <address>" are read. The stack is searched for addresses, so old ones are
among them: an address that does not follow a call instruction is marked, and is no caller.
"""
import bisect
import gzip
import os
import re
import shutil
import struct
import subprocess
import sys

MARK = "_ZN5ghwor3ps510BreadcrumbEPKc"  # "check" in a report is its address


def load(path):
    with (gzip.open if path.endswith(".gz") else open)(path, "rb") as f:
        elf = f.read()
    if elf[:6] != b"\x7fELF\x02\x01":
        sys.exit(f"{path} is no 64-bit ELF file")
    at, = struct.unpack_from("<Q", elf, 0x28)
    size, count = struct.unpack_from("<HH", elf, 0x3A)
    sections = [struct.unpack_from("<IIQQQQIIQQ", elf, at + i * size) for i in range(count)]
    code = [(s[3], s[4], s[5]) for s in sections if s[1] == 1 and s[2] & 4]  # address, offset, size
    symbols = []
    for s in sections:
        if s[1] != 2:
            continue
        names = sections[s[6]][4]
        for name, info, _, section, value, length in struct.iter_unpack("<IBBHQQ", elf[s[4]:s[4] + s[5]]):
            if info & 15 == 2 and section:
                symbols.append((value, length, elf[names + name:elf.index(b"\0", names + name)].decode()))
    if not symbols:
        sys.exit(f"{path} has no symbols")
    return elf, code, sorted(symbols)


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    elf, code, symbols = load(sys.argv[1])
    starts = [s[0] for s in symbols]
    if sys.argv[2] == "-":
        text = sys.stdin.read()
    elif os.path.exists(sys.argv[2]):
        with open(sys.argv[2], encoding="utf-8", errors="replace") as f:
            text = f.read()
    else:
        text = "stack: " + " ".join(sys.argv[2:])

    check = re.search(r"\bcheck ([0-9a-f]{1,16})\b", text)
    mark = next((s[0] for s in symbols if s[2] == MARK), None)
    if check and int(check[1], 16) != mark:
        sys.exit(f"These symbols are of another build: the report says {check[1]}, they say {mark or 0:x}.")
    crash = re.search(r"^crash: .*\bat ([0-9a-f]+)", text, re.M) or re.search(r"\bat ([0-9a-f]{4,})\b", text)
    rows = [("crash", int(crash[1], 16))] if crash else []
    for line in re.findall(r"^stack: ([0-9a-f ]+)$", text, re.M):
        rows += [("stack", int(a, 16)) for a in line.split()]
    if not rows:
        sys.exit("No addresses in it.")

    def called(address):  # a call instruction ends here
        for start, offset, size in code:
            if start + 7 <= address <= start + size:
                b = elf[offset + address - start - 7:offset + address - start]
                return b[2] == 0xE8 or any(b[-n] == 0xFF and b[-n + 1] >> 3 & 7 == 2 for n in (2, 3, 4, 6, 7))
        return False

    out = []
    for kind, address in rows:
        # A return address may be the first byte after the function: the call before it names it.
        look = address - (kind == "stack")
        i = bisect.bisect_right(starts, look) - 1
        name, inside = "?", ""
        if i >= 0 and look < symbols[i][0] + max(symbols[i][1], 1):
            name, inside = symbols[i][2], f" + {address - symbols[i][0]:#x}"
        out.append((kind, address, name, inside, "" if kind == "crash" or called(address) else "   (not after a call)"))
    names = [o[2] for o in out]
    if tool := shutil.which("c++filt") or shutil.which("llvm-cxxfilt"):
        names = subprocess.run([tool, "-n"], input="\n".join(names), capture_output=True, text=True, check=True).stdout.splitlines()
    for (kind, address, _, inside, note), name in zip(out, names):
        print(f"{kind}  {address:8x}  {name}{inside}{note}")


main()
