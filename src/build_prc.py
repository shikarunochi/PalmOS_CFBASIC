#!/usr/bin/env python3
"""Build CFBASIC.prc (CF BASIC) for TRGpro (Palm OS 3.3, DragonBall EZ / 68k).

Basic.c is compiled to 68k assembly with GCC (-mpcrel for
position-independent code, -ffixed-a5 so A5 keeps the Palm OS
globals pointer).  Read-only data is moved after the code and
the result is combined with startup.s, which contains the Palm
OS startup code and trap stubs.  The resulting code resource
must have no relocations; the build fails if any remain.

Requires m68k-linux-gnu-gcc and m68k-linux-gnu-as
(Debian/Ubuntu package gcc-m68k-linux-gnu).  Clang's m68k
backend was tried first but miscompiles at -O1 and above
(for example it schedules a flag-setting move between a
compare and its branch in strlen), and -O0 code is too slow.
"""
import os
import re
import struct
import subprocess
import sys
import time

PALM_EPOCH_OFFSET = 2082844800
GCC = ["m68k-linux-gnu-gcc", "-mcpu=68000"]
AS = ["m68k-linux-gnu-as", "-mcpu=68000"]


def run(cmd):
    print("+", " ".join(cmd))
    subprocess.run(cmd, check=True, timeout=60)


def postprocess(asm):
    text_lines = []
    rodata_lines = []
    bucket = text_lines
    for line in asm.splitlines():
        stripped = line.strip()
        if stripped.startswith(".section"):
            if ".rodata" in stripped:
                bucket = rodata_lines
            elif ".note" in stripped:
                bucket = []
            else:
                raise SystemExit(f"unexpected section: {stripped}")
            continue
        if stripped == ".text":
            bucket = text_lines
            continue
        if stripped.startswith((".file", ".ident", ".addrsig",
                                ".type", ".size", ".p2align", ".align",
                                ".globl")):
            # Local symbols let the assembler resolve PC-relative
            # references itself, leaving no relocations.
            continue
        # Absolute calls/jumps become PC-relative.
        line = re.sub(r"\bjsr\s+([A-Za-z_.$][\w.$]*)",
                      r"bsr.w \1", line)
        line = re.sub(r"\bjmp\s+([A-Za-z_.$][\w.$]*)",
                      r"bra.w \1", line)
        if re.search(r"move\.l\s+#[A-Za-z_.$]", line):
            raise SystemExit(f"absolute address load: {stripped}")
        if re.search(r"\blea\s+[A-Za-z_.$][\w.$]*\s*,", line):
            raise SystemExit(f"absolute lea: {stripped}")
        bucket.append(line)
    return text_lines, rodata_lines


def extract_text(obj_path):
    """Return .text bytes from an ELF32 object, checking that
    there are no relocations against it."""
    data = open(obj_path, "rb").read()
    if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 2:
        raise SystemExit("not a big-endian ELF32 object")
    (shoff,) = struct.unpack_from(">I", data, 32)
    shentsize, shnum, shstrndx = struct.unpack_from(">HHH", data, 46)
    sections = []
    for i in range(shnum):
        off = shoff + i * shentsize
        name, typ, _flags, _addr, offset, size = struct.unpack_from(
            ">IIIIII", data, off)
        sections.append((name, typ, offset, size))
    str_off = sections[shstrndx][2]

    def sec_name(name_off):
        end = data.index(b"\x00", str_off + name_off)
        return data[str_off + name_off:end].decode()

    text = None
    for name, typ, offset, size in sections:
        sname = sec_name(name)
        if sname == ".text":
            text = data[offset:offset + size]
        elif sname.startswith((".rela", ".rel")) and size:
            raise SystemExit(
                f"relocations remain in {sname} ({size} bytes); "
                "code would not be position independent")
    if text is None:
        raise SystemExit("no .text section")
    if len(text) % 2:
        text += b"\x00"
    return text


def build_prc(code1):
    code0 = struct.pack(">IIIIHHHH", 0x28, 64, 8, 0x20,
                        0, 0x3F3C, 1, 0xA9F0)
    # data #0: initialise 64 bytes of globals below A5 to zero.
    data0_body = (
        struct.pack(">i", -64) + bytes([0x5F, 0, 0])
        + bytes(5) + bytes(5) + bytes(3)
    )
    data0 = struct.pack(">I", 22) + data0_body
    # pref #0: priority 30, 8 KB stack, 48 KB minimum heap.
    # Interpreter state lives in a heap allocation.
    pref0 = struct.pack(">HII", 30, 8192, 49152)
    resources = [
        (b"code", 0, code0),
        (b"code", 1, code1),
        (b"data", 0, data0),
        (b"pref", 0, pref0),
        (b"tAIN", 1000, b"CF BASIC\x00"),
        (b"tFRM", 1000, open("form_field.bin","rb").read()),
        (b"tAIB", 1000, open("icon_large.bin", "rb").read()),
        (b"tAIB", 1001, open("icon_small.bin", "rb").read()),
        (b"tver", 1, b"1.0\x00"),
    ]
    now = int(time.time()) + PALM_EPOCH_OFFSET
    header = struct.pack(
        ">32sHHIIIIII4s4sIIH",
        b"CF BASIC".ljust(32, b"\x00"),
        0x0001,          # resource database
        1,               # version
        now, now, 0,     # creation, modification, backup times
        0, 0, 0,         # mod number, app info, sort info
        b"appl",
        b"CF26",         # creator ID
        0, 0,            # unique ID seed, next record list
        len(resources),
    )
    assert len(header) == 78
    offset = len(header) + 10 * len(resources) + 2
    entries = b""
    body = b""
    for rtype, rid, rdata in resources:
        entries += struct.pack(">4sHI", rtype, rid, offset)
        body += rdata
        offset += len(rdata)
    return header + entries + b"\x00\x00" + body


def main():
    run(GCC + [os.environ.get("OPT", "-Os"), "-mpcrel",
               "-fno-builtin", "-fno-stack-protector", "-fno-jump-tables",
               "-fno-asynchronous-unwind-tables", "-ffixed-a5",
               "-S", "Basic.c", "-o", "Basic_gen.s"])
    asm = open("Basic_gen.s").read()
    if "%a5" in asm:
        raise SystemExit("generated code uses A5 (Palm OS globals)")
    text_lines, rodata_lines = postprocess(asm)
    # GNU as uses # for comments; startup.s uses ;.
    startup = "\n".join(
        ("#" + line[1:]) if line.startswith(";") else line
        for line in open("startup.s").read().splitlines()
        if not line.strip().startswith(".globl"))
    combined = (startup + "\n" + "\n".join(text_lines) + "\n" +
                "\n".join(rodata_lines) + "\n")
    open("CFBASIC.s", "w").write(combined)
    run(AS + ["CFBASIC.s", "-o", "CFBASIC.o"])
    code1 = extract_text("CFBASIC.o")
    print(f"code #1: {len(code1)} bytes, no relocations")
    if len(code1) > 32768:
        raise SystemExit("code resource too large for bsr.w range")
    prc = build_prc(code1)
    open("CFBASIC.prc", "wb").write(prc)
    print(f"CFBASIC.prc written ({len(prc)} bytes)")


if __name__ == "__main__":
    sys.exit(main())
