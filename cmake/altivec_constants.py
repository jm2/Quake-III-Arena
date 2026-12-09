#!/usr/bin/env python3
"""Fail the build if AltiVec code loads or stores a vector at an address from the TOC.

GCC puts a vector constant it can't build in registers in the constant pool, and
loads it with lvx through an address from the TOC. lvx ignores the low four bits
of the address, and the XCOFF data section is only aligned to 8 bytes, so such a
constant can come from the wrong 16 bytes. That happened once: every fourth
vertex lost its alpha (code/qcommon/q_altivec.h). A static vector has the same
problem.

  altivec_constants.py OBJDUMP OBJECT_DIR

checks every *_altivec.c object under OBJECT_DIR, and fails if there are none.
"""
import re
import subprocess
import sys
from pathlib import Path

VECTOR_MEMORY = {"lvx", "lvxl", "lvebx", "lvehx", "lvewx", "stvx", "stvxl", "stvebx", "stvehx", "stvewx"}
# instructions whose first operand is not a register they write
NO_WRITE = ("st", "cmp", "b", "mt", "dc", "icbi", "tw", "sync", "isync")
INSTRUCTION = re.compile(r"^\s*([0-9a-f]+):\s+(?:[0-9a-f]{2} ){4}\s*(\S+)\s*(.*)$")
FUNCTION = re.compile(r"^[0-9a-f]+ <(.*)>:$")


def toc_vector_accesses(listing):
    """(function, offset, instruction) for each vector load or store through a TOC address.

    A register holds a TOC address from `lwz rN,d(r2)` until it is written again,
    and passes it on through addi, addis, add and mr. Branches are not followed,
    so a register stays marked to the end of the function: a false alarm is
    possible, a miss is not.
    """
    found = []
    function = "?"
    marked = set()
    for line in listing.splitlines():
        start = FUNCTION.match(line)
        if start:
            function = start.group(1)
            marked = set()
            continue
        instruction = INSTRUCTION.match(line)
        if not instruction:
            continue
        offset, mnemonic, operands = instruction.groups()
        args = [a.strip() for a in operands.split(",")] if operands else []
        if mnemonic in VECTOR_MEMORY:
            if len(args) == 3 and (args[1] in marked or args[2] in marked):
                found.append((function, offset, f"{mnemonic} {operands}"))
            continue
        if not args or not re.fullmatch(r"r\d+", args[0]) or mnemonic.startswith(NO_WRITE):
            continue
        target = args[0]
        if mnemonic == "lwz" and len(args) == 2 and args[1].endswith("(r2)"):
            marked.add(target)
        elif mnemonic in ("addi", "addis", "mr", "add") and any(a in marked for a in args[1:]):
            marked.add(target)
        else:
            marked.discard(target)
    return found


def main(argv):
    if len(argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    objdump, directory = argv[1], Path(argv[2])
    objects = sorted(p for p in directory.rglob("*_altivec.c.o*")
                     if p.is_file() and p.name.endswith((".c.o", ".c.obj")))
    if not objects:
        print(f"altivec_constants.py: no *_altivec.c objects under {directory}", file=sys.stderr)
        return 1
    failed = False
    for path in objects:
        listing = subprocess.run([objdump, "-d", "-Mppc,altivec", str(path)], check=True,
                                 capture_output=True, text=True).stdout
        for function, offset, text in toc_vector_accesses(listing):
            print(f"{path}: {function}+0x{offset}: {text} reads or writes through an address "
                  "from the TOC; build the constant in registers (code/qcommon/q_altivec.h)",
                  file=sys.stderr)
            failed = True
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
