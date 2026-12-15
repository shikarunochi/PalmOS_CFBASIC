#!/usr/bin/env python3
"""Run CFBASIC.prc's 68k code resource in the Unicorn emulator
with mocked Palm OS traps, to verify the startup code, trap
stubs and interpreter together.  Requires: pip install unicorn

Usage: python3 test_emu.py [sample_file]
The sample file is placed in a mock Memo Pad database as the
second memo (the first is an unrelated memo).
"""
import os
import struct
import sys

sys.path.insert(0, "/tmp/pylibs")
from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
from unicorn.m68k_const import (
    UC_CPU_M68K_M68000,
    UC_M68K_REG_A0, UC_M68K_REG_A1, UC_M68K_REG_A2, UC_M68K_REG_A5,
    UC_M68K_REG_D0, UC_M68K_REG_D1, UC_M68K_REG_D2, UC_M68K_REG_PC, UC_M68K_REG_A6,
    UC_M68K_REG_A7,
)

CODE_ADDR = 0x10000
STACK_TOP = 0x1F0000
SENTINEL = 0x1F1000
GLOBALS = 0x190200
A5_VALUE = GLOBALS + 64


def load_code1(path="CFBASIC.prc"):
    data = open(path, "rb").read()
    n = struct.unpack_from(">H", data, 76)[0]
    for i in range(n):
        rtype, rid, off = struct.unpack_from(">4sHI", data, 78 + i * 10)
        if rtype == b"code" and rid == 1:
            end = len(data)
            for j in range(n):
                _t, _i, o = struct.unpack_from(">4sHI", data,
                                               78 + j * 10)
                if off < o < end:
                    end = o
            return data[off:end]
    raise SystemExit("code #1 not found")


class PalmMock:
    def __init__(self, uc, memos):
        self.uc = uc
        self.memos = memos  # list of (addr, bytes)
        self.lines = []
        self.text = []
        self.traps = []
        self.exited = False

    def rd32(self, addr):
        return struct.unpack(">I", self.uc.mem_read(addr, 4))[0]

    def rd16s(self, addr):
        return struct.unpack(">h", self.uc.mem_read(addr, 2))[0]

    def wr32(self, addr, val):
        self.uc.mem_write(addr, struct.pack(">I", val & 0xFFFFFFFF))

    def wr16(self, addr, val):
        self.uc.mem_write(addr, struct.pack(">H", val & 0xFFFF))

    def cstr(self, addr, length):
        return bytes(self.uc.mem_read(addr, length))

    def handle(self, selector, sp):
        uc = self.uc
        # Palm OS clobbers D0/D1/A0/A1 and also D2/A2 (scratch).
        # Stubs must preserve D2/A2 for the C compiler.
        uc.reg_write(UC_M68K_REG_D1, 0x11111111)
        uc.reg_write(UC_M68K_REG_A1, 0x22222222)
        uc.reg_write(UC_M68K_REG_D2, 0xDEADBEEF)
        uc.reg_write(UC_M68K_REG_A2, 0x12345678)
        uc.reg_write(UC_M68K_REG_D0, 0x33333333)
        uc.reg_write(UC_M68K_REG_A0, 0x44444444)
        self.traps.append(selector)

        if selector == 0xA08F:  # SysAppStartup
            app_info_pp = self.rd32(sp)
            prev_pp = self.rd32(sp + 4)
            globals_pp = self.rd32(sp + 8)
            self.wr32(app_info_pp, 0x190000)
            self.wr16(0x190000, 0)  # cmd = normal launch
            self.wr32(prev_pp, 0x190100)
            self.wr32(globals_pp, GLOBALS)
            uc.reg_write(UC_M68K_REG_D0, 0)
        elif selector == 0xA090:  # SysAppExit
            self.exited = True
            assert uc.reg_read(UC_M68K_REG_A5) == A5_VALUE, "A5 changed"
            uc.reg_write(UC_M68K_REG_D0, 0)
        elif selector == 0xA219:  # WinEraseRectangle
            r = self.rd32(sp)
            rect = [self.rd16s(r + 2 * i) for i in range(4)]
            self.lines.append(("ERASE_RECT", rect))
        elif selector in (0xA218, 0xA21A, 0xA21B, 0xA21C,
                          0xA21D, 0xA21E):
            r = self.rd32(sp)
            rect = [self.rd16s(r + 2 * i) for i in range(4)]
            self.lines.append((hex(selector), rect))
        elif selector == 0xA220:  # WinDrawChars
            s = self.rd32(sp)
            length = self.rd16s(sp + 4)
            x = self.rd16s(sp + 6)
            y = self.rd16s(sp + 8)
            self.text.append((x, y, self.cstr(s, length)))
        elif selector == 0xA16B:  # FntCharsWidth
            length = self.rd16s(sp + 4)
            uc.reg_write(UC_M68K_REG_D0, length * 5)
        elif selector in (0xA213, 0xA214, 0xA215, 0xA216):
            pts = [self.rd16s(sp + 2 * i) for i in range(4)]
            self.lines.append((hex(selector), pts))
        elif selector == 0xA11D:  # EvtGetEvent
            event = self.rd32(sp)
            timeout = struct.unpack(
                ">i", uc.mem_read(sp + 4, 4))[0]
            if timeout < 0 and os.environ.get("TAPS"):
                taps = os.environ["TAPS"].split(";")
                if taps and taps[0]:
                    os.environ["TAPS"] = ";".join(taps[1:])
                    if taps[0].startswith("K"):
                        self.wr16(event, 4)  # keyDown
                        self.wr16(event + 8, int(taps[0][1:]))
                    else:
                        x, y = taps[0].split(",")
                        self.wr16(event, 1)  # penDown
                        self.wr16(event + 4, int(x))
                        self.wr16(event + 6, int(y))
                else:
                    self.wr16(event, 22)
            else:
                self.wr16(event, 0 if timeout >= 0 else 22)
        elif selector in (0xA16F, 0xA183, 0xA200, 0xA01E):
            uc.reg_write(UC_M68K_REG_A0, 0x1C0000)
            uc.reg_write(UC_M68K_REG_D0, 0x1C0000)
        elif selector in (0xA171, 0xA174, 0xA179, 0xA17A, 0xA180,
                          0xA184, 0xA185, 0xA1FD, 0xA135, 0xA158,
                          0xA139, 0xA02B, 0xA232, 0xA231, 0xA233):
            uc.reg_write(UC_M68K_REG_D0, 0)
            uc.reg_write(UC_M68K_REG_A0, 0)
        elif selector == 0xA0A9:  # SysHandleEvent
            uc.reg_write(UC_M68K_REG_D0, 0)
        elif selector == 0xA075:  # DmOpenDatabaseByTypeCreator
            typ = bytes(uc.mem_read(sp, 4))
            creator = bytes(uc.mem_read(sp + 4, 4))
            mode = self.rd16s(sp + 8)
            assert typ == b"DATA" and creator == b"memo" and mode in (1, 3), \
                (typ, creator, mode)
            uc.reg_write(UC_M68K_REG_A0, 0x1A0000)
        elif selector == 0xA04F:  # DmNumRecords
            uc.reg_write(UC_M68K_REG_D0, len(self.memos))
        elif selector == 0xA05B:  # DmQueryRecord
            index = self.rd16s(sp + 4)
            uc.reg_write(UC_M68K_REG_A0, 0x1A1000 + index * 0x100)
        elif selector == 0xA021:  # MemHandleLock
            handle = self.rd32(sp)
            index = (handle - 0x1A1000) // 0x100
            uc.reg_write(UC_M68K_REG_A0, self.memos[index][0])
        elif selector == 0xA022:  # MemHandleUnlock
            uc.reg_write(UC_M68K_REG_D0, 0)
        elif selector == 0xA016:  # MemPtrSize
            ptr = self.rd32(sp)
            for addr, blob in self.memos:
                if addr == ptr:
                    uc.reg_write(UC_M68K_REG_D0, len(blob))
        elif selector == 0xA04A:  # DmCloseDatabase
            uc.reg_write(UC_M68K_REG_D0, 0)
        elif selector == 0xA055:  # DmNewRecord
            index_ptr = self.rd32(sp + 4)
            size = self.rd32(sp + 8)
            index = len(self.memos)
            addr = 0x1B0000 + index * 0x4000
            self.memos.append((addr, bytes(size)))
            self.wr16(index_ptr, index)
            uc.reg_write(UC_M68K_REG_A0, 0x1A1000 + index * 0x100)
        elif selector == 0xA076:  # DmWrite
            ptr = self.rd32(sp)
            offset = self.rd32(sp + 4)
            src = self.rd32(sp + 8)
            count = self.rd32(sp + 12)
            data = bytes(uc.mem_read(src, count))
            uc.mem_write(ptr + offset, data)
            for i, (addr, blob) in enumerate(self.memos):
                if addr == ptr:
                    blob = bytearray(blob)
                    blob[offset:offset + count] = data
                    self.memos[i] = (addr, bytes(blob))
            uc.reg_write(UC_M68K_REG_D0, 0)
        elif selector == 0xA0BA:  # SysLibFind
            name_ptr = self.rd32(sp)
            ref_ptr = self.rd32(sp + 4)
            name = bytes(uc.mem_read(name_ptr, 8)).split(b"\x00")[0]
            assert name == b"Ffs.lib", name
            if os.environ.get("CF_FILE") or os.environ.get("CF_DIR"):
                self.wr16(ref_ptr, 7)
                uc.reg_write(UC_M68K_REG_D0, 0)
            else:
                uc.reg_write(UC_M68K_REG_D0, 1)
        elif selector == 0xA2AC:  # SysLibLoad
            assert self.rd32(sp) == 0x6c696272
            assert self.rd32(sp + 4) == 0x4666734c
            uc.reg_write(UC_M68K_REG_D0, 1)
        elif selector == 0xA801:  # FfsLibOpen
            assert self.rd16s(sp) == 7
            uc.reg_write(UC_M68K_REG_D0, 0)
        elif selector == 0xA802:  # FfsLibClose
            assert self.rd16s(sp) == 7
            uc.reg_write(UC_M68K_REG_D0, 0)
        elif selector == 0xA0B8:  # SysLibRemove
            assert self.rd16s(sp) == 7
            uc.reg_write(UC_M68K_REG_D0, 0)
        elif selector == 0xA80A:  # FfsOpen
            assert self.rd16s(sp) == 7
            path_ptr = self.rd32(sp + 2)
            path = bytes(uc.mem_read(path_ptr, 32)).split(b"\x00")[0]
            print("FfsOpen path:", path)
            self.cf_write_mode = self.rd16s(sp + 6) != 0
            if self.cf_write_mode:
                print("FfsOpen write flags:", hex(self.rd16s(sp + 6) & 0xFFFF))
                self.cf_written = b""
                self.cf_write_path = path
                uc.reg_write(UC_M68K_REG_D0, 3)
                return
            if os.environ.get("CF_DIR") and path.startswith(b"A:\\BASIC\\"):
                fn = path.split(b"\\")[-1].decode()
                self.cf_data = open(os.path.join(
                    os.environ["CF_DIR"], fn), "rb").read()
                self.cf_pos = 0
                uc.reg_write(UC_M68K_REG_D0, 3)
            elif path == b"A:\\BASIC.TXT" and os.environ.get("CF_FILE"):
                self.cf_data = open(os.environ["CF_FILE"], "rb").read()
                self.cf_pos = 0
                uc.reg_write(UC_M68K_REG_D0, 3)
            else:
                uc.reg_write(UC_M68K_REG_D0, 0xFFFF)
        elif selector == 0xA80C:  # FfsRead
            assert self.rd16s(sp) == 7
            assert self.rd16s(sp + 2) == 3
            buf = self.rd32(sp + 4)
            num = self.rd16s(sp + 8)
            chunk = self.cf_data[self.cf_pos:self.cf_pos + num]
            uc.mem_write(buf, chunk)
            self.cf_pos += len(chunk)
            uc.reg_write(UC_M68K_REG_D0, len(chunk))
        elif selector == 0xA013:  # MemPtrNew
            size = self.rd32(sp)
            addr = 0x180000
            print("MemPtrNew", size, hex(addr))
            uc.reg_write(UC_M68K_REG_A0, addr)
            uc.reg_write(UC_M68K_REG_D0, addr)
        elif selector == 0xA012:  # MemPtrFree
            uc.reg_write(UC_M68K_REG_D0, 0)
        elif selector == 0xA80D:  # FfsWrite
            assert self.rd16s(sp) == 7
            assert self.rd16s(sp + 2) == 3
            buf = self.rd32(sp + 4)
            num = self.rd16s(sp + 8)
            self.cf_written += bytes(uc.mem_read(buf, num))
            print("FfsWrite:", self.cf_written)
            if os.environ.get("CF_DIR"):
                fn = self.cf_write_path.split(b"\\")[-1].decode()
                open(os.path.join(os.environ["CF_DIR"], fn), "wb").write(self.cf_written)
            uc.reg_write(UC_M68K_REG_D0, num)
        elif selector == 0xA80B:  # FfsClose
            assert self.rd16s(sp) == 7
            assert self.rd16s(sp + 2) == 3
            uc.reg_write(UC_M68K_REG_D0, 0)
        elif selector in (0xA807, 0xA808, 0xA809):  # Findfirst/next/done
            if selector == 0xA807:
                assert self.rd16s(sp) == 7
                path_ptr = self.rd32(sp + 2)
                path = bytes(uc.mem_read(path_ptr, 24)).split(b"\x00")[0]
                print("Findfirst:", path, "attrib", hex(self.rd16s(sp + 6) & 0xFFFF))
                self.find_list = []
                if os.environ.get("CF_DIR") and path.startswith(b"A:\\BASIC\\"):
                    ext = path.rsplit(b".", 1)[-1].decode()
                    for fn in sorted(os.listdir(os.environ["CF_DIR"])):
                        if fn.upper().endswith("." + ext):
                            self.find_list.append(fn.upper())
                self.find_idx = 0
                blk = self.rd32(sp + 8)
            else:
                blk = self.rd32(sp + 2)
            if selector == 0xA809:
                uc.reg_write(UC_M68K_REG_D0, 0)
            elif self.find_idx < len(self.find_list):
                name = self.find_list[self.find_idx].encode()
                self.find_idx += 1
                uc.mem_write(blk, bytes(320))
                uc.mem_write(blk + 21, bytes([0x20]))
                uc.mem_write(blk + 30, name + b"\x00")
                uc.reg_write(UC_M68K_REG_D0, 0)
            else:
                uc.reg_write(UC_M68K_REG_D0, 0xFFFF)
        elif selector == 0xA05E:  # DmReleaseRecord
            index = self.rd16s(sp + 4)
            dirty = bytes(uc.mem_read(sp + 7, 1))[0]
            assert dirty == 1, dirty
            uc.reg_write(UC_M68K_REG_D0, 0)
        else:
            raise SystemExit(f"unmocked trap {selector:#06x}")


def run(sample_path):
    code = load_code1(os.environ.get("PRC", "CFBASIC.prc"))
    uc = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    uc.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    uc.mem_map(0, 0x200000)
    uc.mem_write(CODE_ADDR, code)
    memo_texts = [b"Shopping list\nmilk\neggs\x00",
                  open(sample_path, "rb").read() + b"\x00"]
    memos = []
    addr = 0x1B0000
    for blob in memo_texts:
        uc.mem_write(addr, blob)
        memos.append((addr, blob))
        addr += 0x4000
    mock = PalmMock(uc, memos)

    trace = []

    def hook(uc_, address, size, _data):
        trace.append(address)
        if len(trace) > 50:
            del trace[0]
        if bytes(uc_.mem_read(address, 2)) == b"\x4e\x4f":
            selector = struct.unpack(
                ">H", uc_.mem_read(address + 2, 2))[0]
            mock.handle(selector, uc_.reg_read(UC_M68K_REG_A7))
            uc_.reg_write(UC_M68K_REG_PC, address + 4)

    # Hook only the trap instruction sites, for speed.
    known = {0xA08F, 0xA090, 0xA219, 0xA218, 0xA21A, 0xA21B,
             0xA21C, 0xA21D, 0xA21E, 0xA220, 0xA16B, 0xA213, 0xA16F, 0xA171, 0xA174, 0xA179, 0xA17A, 0xA180, 0xA183, 0xA184, 0xA185, 0xA1FD, 0xA200, 0xA135, 0xA139, 0xA158, 0xA01E, 0xA02B, 0xA232, 0xA231, 0xA233,
             0xA214, 0xA215, 0xA216, 0xA11D, 0xA0A9, 0xA075,
             0xA04F, 0xA05B, 0xA021, 0xA022, 0xA016, 0xA04A,
             0xA055, 0xA076, 0xA05E, 0xA0BA, 0xA2AC, 0xA0B8,
             0xA801, 0xA802, 0xA80A, 0xA80B, 0xA80C, 0xA807, 0xA808, 0xA809, 0xA80D, 0xA013, 0xA012}
    sites = 0
    for off in range(0, len(code) - 3, 2):
        if code[off:off + 2] == b"\x4e\x4f":
            selector = struct.unpack_from(">H", code, off + 2)[0]
            if selector in known:
                uc.hook_add(UC_HOOK_CODE, hook,
                            begin=CODE_ADDR + off,
                            end=CODE_ADDR + off)
                sites += 1
    print(f"trap sites hooked: {sites}")
    uc.reg_write(UC_M68K_REG_A7, STACK_TOP - 4)
    uc.mem_write(STACK_TOP - 4, struct.pack(">I", SENTINEL))
    uc.reg_write(UC_M68K_REG_A5, A5_VALUE)
    if os.environ.get("PROFILE"):
        counts = {}
        def prof(uc_, address, size, _data):
            counts[address] = counts.get(address, 0) + 1
        uc.hook_add(UC_HOOK_CODE, prof)
        mock.profile_counts = counts
    try:
        uc.emu_start(CODE_ADDR, SENTINEL, count=int(os.environ.get("COUNT", "500000000")))
    except Exception as exc:
        print(f"emulation stopped: {exc}")
        print(f"PC={uc.reg_read(UC_M68K_REG_PC):#x} "
              f"SP={uc.reg_read(UC_M68K_REG_A7):#x}")
        print("last PCs:", [hex(a) for a in trace[-20:]])
        print("traps:", [hex(t) for t in mock.traps])
        print(f"A0={uc.reg_read(UC_M68K_REG_A0):#x} A6={uc.reg_read(UC_M68K_REG_A6):#x} D0={uc.reg_read(UC_M68K_REG_D0):#x}")
        mem = bytes(uc.mem_read(0x100000, 0x100000))
        idx = mem.find(b"PRINT")
        print("PRINT in stack at", hex(0x100000 + idx) if idx >= 0
              else None, repr(mem[idx - 16:idx + 32]) if idx >= 0
              else b"")
        print("text:", mock.text)
        print("lines:", mock.lines)
        raise
    if hasattr(mock, "profile_counts"):
        for addr, n in sorted(mock.profile_counts.items(),
                              key=lambda kv: -kv[1])[:30]:
            print(f"profile {addr - CODE_ADDR:#06x} {n}")
    print(f"exited={mock.exited} traps={len(mock.traps)} "
          f"lines={len(mock.lines)} text={len(mock.text)}")
    assert mock.exited, "SysAppExit was not called"
    # Reconstruct printed text lines by y coordinate.
    rows = {}
    for x, y, blob in mock.text:
        rows.setdefault(y, []).append((x, blob))
    for y in sorted(rows):
        line = b"".join(b for _x, b in sorted(rows[y]))
        print(f"y={y}: {line.decode('ascii', 'replace')}")
    draw = [l for l in mock.lines if l[0] == "0xa213"]
    print(f"traps: {len(mock.traps)}, WinDrawLine calls: {len(draw)}")
    if os.environ.get("PRC"):
        for addr, blob in mock.memos:
            print("memo:", repr(blob[:40]))
    print("EMU TEST OK")


if __name__ == "__main__":
    run(sys.argv[1] if len(sys.argv) > 1
        else "sample_mexican_hat.txt")
