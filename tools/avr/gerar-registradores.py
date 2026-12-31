#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes src/avr/src/ChipRegisters.inc: where each register, flag bit and
interrupt vector of the AVR chips is.

The numbers are those of the datasheets; they are read from the device headers
of avr-libc (BSD licence), by asking the preprocessor of avr-gcc for its list
of macros. Only names and numbers come out. A new chip: add its name below and
its pins in ChipData.cpp, then run

    python3 tools/avr/gerar-registradores.py      (needs gcc-avr and avr-libc)
"""
import pathlib
import re
import subprocess

CHIPS = ["atmega328p", "atmega328", "atmega168p", "atmega88p", "atmega8", "atmega16", "atmega32",
         "atmega644p", "atmega1284p", "atmega2560", "attiny85", "attiny84", "attiny2313"]

# Bits whose place changes from chip to chip (the others are fixed, and the
# code of the peripheral has them).
BITS = re.compile(r"^(TOV\d|TOIE\d|OCF\d[ABC]?|OCIE\d[ABC]?|ICF\d|T?ICIE\d|INT\d|INTF\d|ISC\d\d?|PCIE\d?|PCIF\d?"
                  r"|SE|SM[012]|PUD|PSR\w+|TSM|WDCE|WDTOE)$")

# Vectors have several spellings; one of them is used here.
VECTORS = [(r"^TIM(\d)_", r"TIMER\1_"), (r"^USART_", "USART0_"), (r"^(USART\d_[RT]X)C$", r"\1"),
           (r"^(TIMER\d_COMP)$", r"\1A"), (r"^(ANA|ANALOG)_COMP$", "ANALOG_COMP"),
           (r"^(EE_RDY|EEPROM_READY)$", "EE_READY"), (r"^(WDT_OVERFLOW|WATCHDOG)$", "WDT"), (r"^PCINT$", "PCINT0"),
           (r"^USI_OVERFLOW$", "USI_OVF"), (r"^USI_STR$", "USI_START"), (r"^SPM_RDY$", "SPM_READY")]


def macros(chip):
    out = subprocess.run(["avr-gcc", f"-mmcu={chip}", "-E", "-dM", "-include", "avr/io.h", "-x", "c", "/dev/null"],
                         check=True, capture_output=True, text=True).stdout
    return dict(re.findall(r"^#define (\w+) +(\S.*?) *$", out, re.M))


def value(m, text):
    for _ in range(8):
        text = text.strip().strip("()")
        if re.fullmatch(r"0[xX][0-9a-fA-F]+|\d+", text):
            return int(text, 0)
        if text not in m:
            return None
        text = m[text]
    return None


def register(m, text):
    for _ in range(4):
        hit = re.fullmatch(r"_SFR_(IO|MEM)(8|16) ?\((\w+)\)", text)
        if hit:
            return (int(hit[3], 0) + (0x20 if hit[1] == "IO" else 0)), hit[2] == "16"
        text = m.get(text, "")
    return None


def chip(name):
    m = macros(name)
    regs, bits, vectors = {}, {}, {}
    for k, v in m.items():
        if k.startswith(("_", "AVR_")):
            continue
        r = register(m, v)
        if r:
            regs[k] = r[0]
        elif BITS.match(k) and (n := value(m, v)) is not None and n < 8:
            bits[k] = n
        elif k.endswith("_vect_num"):
            n = value(m, v)
            k = k[:-9]
            for a, b in VECTORS:
                k = re.sub(a, b, k)
            vectors[k] = n
    ends = {k: value(m, m[k]) for k in ("RAMSTART", "RAMEND", "FLASHEND", "E2END")}
    step = 4 if ends["FLASHEND"] > 0x1FFF else 2  # a vector is a JMP, or an RJMP up to 8 KB
    sig = "".join("%02X" % value(m, m[f"SIGNATURE_{i}"]) for i in range(3))

    def text(d):
        lines, line = [], ""
        for k, n in sorted(d.items(), key=lambda x: (x[1], x[0])):
            if len(line) > 90:
                lines.append(line)
                line = ""
            line += f"{k}={n} "
        lines.append(line)
        return "\n     ".join(f'"{x}"' for x in lines)
    return (f'    {{"{name}", 0x{sig}, 0x{ends["RAMSTART"]:X}, 0x{ends["RAMEND"]:X}, 0x{ends["FLASHEND"]:X}, '
            f'0x{ends["E2END"]:X}, {step},\n     {text(regs)},\n     {text(bits)},\n     {text(vectors)}}},\n')


root = pathlib.Path(__file__).resolve().parents[2]
(root / "src/avr/src/ChipRegisters.inc").write_text(
    "// SPDX-License-Identifier: GPL-3.0-or-later\n"
    "// Written by tools/avr/gerar-registradores.py. Do not edit.\n"
    "// Registers are data addresses (I/O address + 0x20).\n" + "".join(chip(c) for c in CHIPS))
