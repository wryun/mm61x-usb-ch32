#!/usr/bin/env python3
"""
Packs synthetic mm6108.bin/bcf_boardtype_0001.bin, morse.ko, and /init into
a newc initramfs, boots the UML kernel unprivileged, and validates end-to-end
morse.ko (CONFIG_MORSE_USB=y) tests against real ch32-usb-morse protocol code.
"""

import os
import stat
import struct
import subprocess
import sys
import tempfile


def p32(val: int) -> bytes:
    return struct.pack("<I", val & 0xFFFFFFFF)


def p16(val: int) -> bytes:
    return struct.pack("<H", val & 0xFFFF)


def build_elf32_shdr(name_off: int, sh_type: int, addr: int, offset: int, size: int) -> bytes:
    return struct.pack("<IIIIIIIIII", name_off, sh_type, 0, addr, offset, size, 0, 0, 1, 0)


def generate_mm6108_fw() -> bytes:
    fw_payload = bytes(((i * 131 + (i >> 8) * 17 + 0x5A) & 0xFF) for i in range(40960))
    # MORSE_FW_INFO_TLV_BCF_ADDR = 1, MORSE_FW_INFO_TLV_BCF_SIZE = 3
    fw_info_tlv = (
        p16(1) + p16(4) + p32(0x80110000) +
        p16(3) + p16(4) + p32(2048)
    )

    shstrtab = b"\x00.fw_info\x00.shstrtab\x00"
    off_fw_info_name = 1
    off_shstr_name = len(b"\x00.fw_info\x00")

    ehdr_size = 52
    phdr_size = 32
    payload_off = ehdr_size + phdr_size
    fw_info_off = payload_off + len(fw_payload)
    shstr_off = fw_info_off + len(fw_info_tlv)
    shoff = shstr_off + len(shstrtab)

    ehdr = (
        b"\x7fELF"
        + bytes([1, 1, 1])  # ELFCLASS32, ELFDATA2LSB, EV_CURRENT
        + bytes(9)
        + p16(2)            # ET_EXEC
        + p16(0xF3)         # EM_RISCV
        + p32(1)
        + p32(0x80100000)   # e_entry
        + p32(ehdr_size)    # e_phoff
        + p32(shoff)        # e_shoff
        + p32(0)
        + p16(ehdr_size)
        + p16(phdr_size)
        + p16(1)            # e_phnum
        + p16(40)           # e_shentsize
        + p16(3)            # e_shnum
        + p16(2)            # e_shstrndx
    )

    phdr = struct.pack(
        "<IIIIIIII",
        1,              # PT_LOAD
        payload_off,    # p_offset
        0x80100000,     # p_vaddr
        0x80100000,     # p_paddr
        len(fw_payload),
        len(fw_payload),
        7,              # PF_R|PF_W|PF_X
        4,
    )

    sh0 = build_elf32_shdr(0, 0, 0, 0, 0)
    sh1 = build_elf32_shdr(off_fw_info_name, 1, 0, fw_info_off, len(fw_info_tlv))
    sh2 = build_elf32_shdr(off_shstr_name, 3, 0, shstr_off, len(shstrtab))

    return ehdr + phdr + fw_payload + fw_info_tlv + shstrtab + sh0 + sh1 + sh2


def generate_bcf() -> bytes:
    board_cfg = bytes(((i * 37 + 0x11) & 0xFF) for i in range(256))
    regdom_cfg = bytes(((i * 73 + 0x22) & 0xFF) for i in range(128))

    shstrtab = b"\x00.board_config\x00.regdom_AU\x00.shstrtab\x00"
    off_board = 1
    off_reg = off_board + len(".board_config\x00")
    off_shstr = off_reg + len(".regdom_AU\x00")

    ehdr_size = 52
    board_off = ehdr_size
    reg_off = board_off + len(board_cfg)
    shstr_off = reg_off + len(regdom_cfg)
    shoff = shstr_off + len(shstrtab)

    ehdr = (
        b"\x7fELF"
        + bytes([1, 1, 1])
        + bytes(9)
        + p16(1)            # ET_REL
        + p16(0xF3)
        + p32(1)
        + p32(0)
        + p32(0)            # e_phoff
        + p32(shoff)
        + p32(0)
        + p16(ehdr_size)
        + p16(32)
        + p16(0)
        + p16(40)
        + p16(4)            # e_shnum
        + p16(3)            # e_shstrndx
    )

    sh0 = build_elf32_shdr(0, 0, 0, 0, 0)
    sh1 = build_elf32_shdr(off_board, 1, 0, board_off, len(board_cfg))
    sh2 = build_elf32_shdr(off_reg, 1, 0, reg_off, len(regdom_cfg))
    sh3 = build_elf32_shdr(off_shstr, 3, 0, shstr_off, len(shstrtab))

    return ehdr + board_cfg + regdom_cfg + shstrtab + sh0 + sh1 + sh2 + sh3


def cpio_entry(name: str, mode: int, data: bytes = b"") -> bytes:
    name_bytes = name.encode("ascii") + b"\x00"
    hdr = (
        f"070701"
        f"{0:08X}{mode:08X}{0:08X}{0:08X}"
        f"{1:08X}{0:08X}{len(data):08X}"
        f"{0:08X}{0:08X}{0:08X}{0:08X}"
        f"{len(name_bytes):08X}{0:08X}"
    ).encode("ascii")
    out = bytearray(hdr + name_bytes)
    while len(out) % 4 != 0:
        out.append(0)
    out.extend(data)
    while len(out) % 4 != 0:
        out.append(0)
    return bytes(out)


def build_initramfs(init_bin_path: str, morse_ko_path: str, out_cpio_path: str) -> None:
    with open(init_bin_path, "rb") as f:
        init_bytes = f.read()
    with open(morse_ko_path, "rb") as f:
        morse_ko_bytes = f.read()

    mm6108_fw = generate_mm6108_fw()
    bcf_fw = generate_bcf()

    dir_mode = stat.S_IFDIR | 0o755
    file_mode = stat.S_IFREG | 0o644
    exec_mode = stat.S_IFREG | 0o755

    chunks = [
        cpio_entry("dev", dir_mode),
        cpio_entry("proc", dir_mode),
        cpio_entry("sys", dir_mode),
        cpio_entry("lib", dir_mode),
        cpio_entry("lib/modules", dir_mode),
        cpio_entry("lib/modules/morse.ko", file_mode, morse_ko_bytes),
        cpio_entry("lib/firmware", dir_mode),
        cpio_entry("lib/firmware/morse", dir_mode),
        cpio_entry("lib/firmware/morse/mm6108.bin", file_mode, mm6108_fw),
        cpio_entry("lib/firmware/morse/bcf_boardtype_0001.bin", file_mode, bcf_fw),
        cpio_entry("init", exec_mode, init_bytes),
        cpio_entry("TRAILER!!!", 0),
    ]

    os.makedirs(os.path.dirname(os.path.abspath(out_cpio_path)), exist_ok=True)
    with open(out_cpio_path, "wb") as f:
        for c in chunks:
            f.write(c)


def main() -> int:
    if len(sys.argv) != 5:
        print(f"Usage: {sys.argv[0]} <uml_linux> <morse_ko> <uml_init_bin> <initramfs.cpio>",
              file=sys.stderr)
        return 2

    uml_linux, morse_ko, init_bin, cpio_path = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
    build_initramfs(init_bin, morse_ko, cpio_path)

    with tempfile.TemporaryDirectory(prefix="uml_morse_") as uml_dir:
        cmd = [
            uml_linux,
            f"initrd={cpio_path}",
            f"uml_dir={uml_dir}",
            "mem=128M",
            "con=null",
            "con0=fd:0,fd:1",
            "ssl=null",
            "panic=-1",
        ]
        print(f"Running UML end-to-end test: {' '.join(cmd)}", flush=True)
        try:
            res = subprocess.run(
                cmd,
                stdin=subprocess.DEVNULL,
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                text=True,
                errors="replace",
                timeout=90,
            )
        except subprocess.TimeoutExpired as exc:
            print("UML test timed out after 90s!", file=sys.stderr)
            if exc.stdout:
                out_txt = exc.stdout if isinstance(exc.stdout, str) else exc.stdout.decode(errors="replace")
                print(out_txt, file=sys.stderr)
            return 1

    output = res.stdout
    bad_markers = ["UML_MORSE_TEST_FAIL", "BUG:", "Oops:", "Kernel panic", "Call Trace:"]
    found_bad = [m for m in bad_markers if m in output]
    has_pass = "UML_MORSE_TEST_PASS" in output

    if not has_pass or found_bad or res.returncode != 0:
        print("=== UML Console Output (FAILURE) ===", file=sys.stderr)
        print(output, file=sys.stderr)
        print(
            f"=== UML Result: rc={res.returncode}, has_pass={has_pass}, bad_markers={found_bad} ===",
            file=sys.stderr,
        )
        return 1

    for line in output.splitlines():
        if "UML TEST:" in line or "UML_MORSE_TEST_" in line:
            print(line)
    print("UML kernel-in-the-loop verification succeeded cleanly (zero Oops/BUG/panic).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
