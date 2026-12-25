#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# This file is part of PiscaLab.
# Copyright (C) 2026 The PiscaLab contributors
"""Rebuilds the ROM images of the ESP32 family from Espressif's Apache-2.0 ELFs.

conferir.py folder-with-the-elfs [folder with the .bin files to compare]

This shows where the .bin files used by the ESP32 simulator come from; the
build does not need it. See LEIA-ME.txt.
"""
import hashlib
import struct
import sys
from pathlib import Path

ROM_BASE = 0x40000000
ROM_SIZE = 455722
ROM_SIZE_NEW = 0x60000  # ESP32-C3 and ESP32-S3
SHA256 = {
    "esp32-v3-rom.bin": "9115bbcd03da9f54d3baca5ad94d588a43da54ed332347137ba3dc9010df258b",
    "esp32-v3-rom-app.bin": "6d3240e7cdb1ec9c1d683515e0a8578e9fb8ece3e7736cb9a996512c656e8442",
    "esp32c3-rom.bin": "0de1e65020e803bea0d7443dca149d61895e01fca3bb9c82d073234eebd73f99",
    "esp32s3_rev0_rom.bin": "b5c7090cc22efce51c1323cef31ca96fcd673a5b1d1b1017e219d393f2659913",
}
# Initial values of the RAM: the ELF has them, but not where the ROM keeps them.
DATA_OFFSET = {
    ".data_c": 0xD670, ".data_phyrom": 0xD6C0, ".data_spi_flash": 0xD870, ".data_btdm": 0xD890,
    ".data_etsc_pro": 0xF0D0, ".data_xtos_pro": 0xF0E0,
}
# The second core runs the same code with its own RAM, 0x3f10 further on:
# these words hold addresses of that RAM.
APP_SHIFT = 0x3F10
APP_WORDS = [
    0x016C, 0x0438, 0x0440, 0x0560, 0x0580, 0x0584, 0x0598, 0x05A0, 0x05B8, 0x05BC, 0x05C8, 0x05CC,
    0x666C, 0x6670, 0x6684, 0x66B8, 0x67AC, 0x6878, 0x6888, 0x82F8, 0x844C, 0x8450, 0x84DC, 0x8530,
    0x8720, 0x8728, 0x8CE4, 0x8FBC, 0x8FCC, 0x9BB0, 0x9BB4, 0x9BB8, 0x9D38, 0x9D3C, 0xD528, 0xD52C,
    0xD578, 0xD57C, 0xD588, 0xD58C, 0xD5B8, 0xD5BC, 0xD5F4, 0xD5F8, 0xD630, 0xD634, 0xD63C, 0xD640,
    0xD660, 0xD664, 0xFC84,
]


# ESP32-C3 and ESP32-S3: the constants are seen at a second address, and the
# initial values of the RAM come one after the other, in this order.
RODATA_SHIFT = 0x3FEC0000
DATA_ORDER = (
    [".data.interface." + n for n in ("bluetooth", "ecc", "cache", "esp_flash", "spi_flash_chips",
                                      "spiflash_legacy", "opi_flash", "esp-dsp", "common")]
    + [".static_dram_start"]
    + [".data_" + n for n in ("xtos", "usbdev", "uart", "btdm", "coexist_rom", "net80211_rom",
                              "pp_rom", "phyrom", "spi_flash", "cache", "ets_delay")]
)


def sections_of(elf):
    shoff = struct.unpack_from("<I", elf, 32)[0]
    shnum, shstrndx = struct.unpack_from("<HH", elf, 48)
    sections = [struct.unpack_from("<6I", elf, shoff + 40 * i) for i in range(shnum)]
    names = sections[shstrndx][4]
    result = {}
    for name, kind, _, addr, offset, size in sections:
        if kind == 1 and size:  # PROGBITS
            text = elf[names + name:elf.index(b"\0", names + name)].decode()
            result[text] = (addr, elf[offset:offset + size])
    return result


def new_rom_image(elf):
    rom = bytearray(ROM_SIZE_NEW)
    sections = sections_of(elf)
    end = 0
    for name, (addr, data) in sections.items():
        if ROM_BASE <= addr < ROM_BASE + ROM_SIZE_NEW:
            rom[addr - ROM_BASE:addr - ROM_BASE + len(data)] = data
            end = max(end, addr - ROM_BASE + len(data))
        elif name in (".rodata", ".rodata.interface"):
            rom[addr - RODATA_SHIFT:addr - RODATA_SHIFT + len(data)] = data
    for name in DATA_ORDER:
        if name in sections:
            data = sections[name][1]
            rom[end:end + len(data)] = data
            end += len(data)
    return bytes(rom)


def rom_images(elf):
    pro = bytearray(ROM_SIZE)
    phoff, shoff = struct.unpack_from("<II", elf, 28)
    phnum = struct.unpack_from("<H", elf, 44)[0]
    shnum, shstrndx = struct.unpack_from("<HH", elf, 48)
    for i in range(phnum):
        kind, offset, _, addr, size = struct.unpack_from("<5I", elf, phoff + 32 * i)
        if kind == 1 and size and ROM_BASE <= addr < ROM_BASE + ROM_SIZE:
            pro[addr - ROM_BASE:addr - ROM_BASE + size] = elf[offset:offset + size]
    sections = [struct.unpack_from("<6I", elf, shoff + 40 * i) for i in range(shnum)]
    names = sections[shstrndx][4]
    for name, _, _, _, offset, size in sections:
        text = elf[names + name:elf.index(b"\0", names + name)].decode()
        if text in DATA_OFFSET:
            at = DATA_OFFSET[text]
            pro[at:at + size] = elf[offset:offset + size]
    app = bytearray(pro)
    for at in APP_WORDS:
        struct.pack_into("<I", app, at, struct.unpack_from("<I", pro, at)[0] + APP_SHIFT)
    return {"esp32-v3-rom.bin": bytes(pro), "esp32-v3-rom-app.bin": bytes(app)}


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    elfs = Path(sys.argv[1])
    images = rom_images((elfs / "esp32_rev300_rom.elf").read_bytes())
    images["esp32c3-rom.bin"] = new_rom_image((elfs / "esp32c3_rev3_rom.elf").read_bytes())
    images["esp32s3_rev0_rom.bin"] = new_rom_image((elfs / "esp32s3_rev0_rom.elf").read_bytes())
    ok = True
    for name, data in images.items():
        same = hashlib.sha256(data).hexdigest() == SHA256[name]
        if len(sys.argv) == 3:
            same = same and (Path(sys.argv[2]) / name).read_bytes() == data
        print(f"{name}: {'igual' if same else 'DIFERENTE'}")
        ok = ok and same
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
