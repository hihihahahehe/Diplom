"""Verify the linked GNU images without running firmware on a host."""
import argparse
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from build_gnu import GNU_STARTUP, OUT, PROFILES, ROOT, manifest, toolchain


def check(condition, message):
    if not condition:
        raise ValueError(message)


def verify(profile, tools):
    base = OUT / profile / f"Diplom_F405_{profile}"
    elf = base.with_suffix(".elf")
    data = elf.read_bytes()
    check(data[:7] == b"\x7fELF\x01\x01\x01", "expected little-endian ELF32")
    kind, machine, _, entry, phoff, _, flags, _, phsize, phcount = struct.unpack_from(
        "<HHIIIIIHHH", data, 16)
    check(kind == 2 and machine == 40 and flags & 0x600 == 0x400, "expected hard-float ARM executable")
    for index in range(phcount):
        segment, _, virtual, _, _, size, permissions, _ = struct.unpack_from(
            "<8I", data, phoff + index * phsize)
        if segment == 1 and size:
            check(permissions & 3 != 3, "writable executable segment")
            check((0x08000000 <= virtual < virtual + size <= 0x08100000) or
                  (0x20000000 <= virtual < virtual + size <= 0x2001F000), "segment outside Flash/SRAM")

    symbols = {}
    output = subprocess.check_output([tools["nm"], "--defined-only", elf], text=True)
    for line in output.splitlines():
        address, kind, name = line.split(maxsplit=2)
        symbols[name] = (int(address, 16), kind)

    def addr(name):
        return symbols[name][0]

    image = base.with_suffix(".bin").read_bytes()
    vectors = struct.unpack_from("<98I", image)
    check(vectors[0] == addr("__stack_top") == 0x20020000, "initial MSP")
    check(vectors[1] == (addr("Reset_Handler") | 1) == entry, "reset vector")
    check(addr("g_pfnVectors") == 0x08000000, "vector address")
    check(addr("__stack_top") - addr("__stack_bottom") == 4096, "stack reservation")
    check(addr("__heap_end") - addr("__heap_start") == 1024, "heap reservation")
    check(addr("__init_array_end") > addr("__init_array_start"), "missing C++ constructors")
    start, end = addr("__data_start"), addr("__data_end")
    check(0x20000000 <= start <= end <= addr("__bss_start"), "data copy range")
    check(0x08000000 <= addr("__data_load") <= 0x08000000 + len(image) - (end - start),
          "data load range")
    check(addr("__bss_start") <= addr("__bss_end") <= addr("__heap_start") <=
          addr("__heap_end") <= addr("__stack_bottom"), "bss or heap range")

    assembly = (ROOT / GNU_STARTUP).read_text().split("g_pfnVectors:", 1)[1]
    names = re.findall(r"^\s+(?:irq|\.word)\s+(\w+)$", assembly, re.M)
    check(len(names) == len(vectors), "vector count")
    for index, name in enumerate(names):
        expected = 0 if name == "0" else addr(name)
        if index != 0 and expected:
            expected |= 1
        check(vectors[index] == expected, f"vector {index}: {name}")

    cmsis = next((ROOT / "Drivers").rglob("stm32f405xx.h")).read_text(encoding="utf-8", errors="replace")
    for name, number in re.findall(r"^\s+(\w+)_IRQn\s*=\s*(\d+),", cmsis, re.M):
        check(names[int(number) + 16] == f"{name}_IRQHandler", f"CMSIS IRQ {name}")
    handlers = re.findall(r"^void\s+(\w+)\(void\)", (ROOT / "Src/stm32f4xx_it.c").read_text(), re.M)
    for name in handlers:
        check(name in names and symbols[name][1] == "T", f"unbound IRQ {name}")
    check(not subprocess.check_output([tools["nm"], "-u", elf], text=True).strip(),
          "unresolved symbols")

    with tempfile.TemporaryDirectory() as temp:
        decoded = Path(temp) / "decoded.bin"
        subprocess.run([tools["objcopy"], "-I", "ihex", "-O", "binary",
                        base.with_suffix(".hex"), decoded], check=True)
        check(decoded.read_bytes() == image, "HEX and BIN differ")
    map_text = base.with_suffix(".map").read_text(errors="replace")
    check(all(name in map_text for name in (".isr_vector", ".init_array", ".text", ".heap", ".stack")),
          "missing sections in map")
    expected_flags, sources = manifest(profile)
    log = (base.parent / "build.log").read_text(encoding="utf-8")
    check(all(flag in log for flag in expected_flags), "missing compile flags")
    check(all(source.stem + ".o" in log for source in sources), "missing compile units")
    print(f"{profile}: hard-float, IRQs, C++ init, memory regions, ELF/HEX/BIN and MAP OK")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--toolchain-bin", type=Path)
    try:
        tools, _ = toolchain(parser.parse_args().toolchain_bin)
        for profile in PROFILES:
            verify(profile, tools)
    except (ValueError, KeyError, OSError, subprocess.SubprocessError) as error:
        sys.exit(f"GNU image check failed: {error}")
