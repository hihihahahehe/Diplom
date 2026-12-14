"""Build the STM32F405 firmware with Arm GNU Toolchain and Python alone."""
import argparse
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "Build_GNU"
MDK = ROOT / "MDK-ARM"
PROFILES = ("BASE", "HMAC", "ASCON", "ALL")
CPU = ("-mcpu=cortex-m4", "-mthumb", "-mfpu=fpv4-sp-d16", "-mfloat-abi=hard")
FLAGS = (*CPU, "-Os", "-g", "-ffunction-sections", "-fdata-sections")
LANG = {".c": ("gcc", "-std=c99"), ".cpp": ("g++", "-std=c++98",
        "-fno-exceptions", "-fno-rtti"), ".S": ("gcc",)}
GNU_STARTUP = Path("GNU/startup_stm32f405xx_gcc.S")
GNU_SUPPORT = Path("GNU/syscalls.c")


def project_path(raw, suffix=None):
    path = (MDK / raw.replace("\\", "/")).resolve()
    if not path.is_relative_to(ROOT) or not (path.is_dir() if suffix is None else path.is_file()):
        raise ValueError(f"Invalid Keil path: {raw}")
    return path.relative_to(ROOT)


def manifest(profile):
    basename = "Diplom_F405" if profile == "ALL" else f"Diplom_F405_{profile}"
    target, = ET.parse(MDK / f"{basename}.uvproj").findall("Targets/Target")
    if target.findtext("TargetName") != profile:
        raise ValueError(f"Unexpected target in {basename}")
    controls = target.find("TargetOption/TargetArmAds/Cads/VariousControls")
    flags = [f"-D{part.strip()}" for part in controls.findtext("Define").split(",") if part.strip()]
    flags += [f"-I{project_path(part.strip())}" for part in controls.findtext("IncludePath").split(";")
              if part.strip()]

    sources = []
    for group in target.findall("Groups/Group"):
        for entry in group.findall("Files/File"):
            if any(parent.findtext(f"{option}/CommonProperty/IncludeInBuild") == "0"
                   for parent, option in ((group, "GroupOption"), (entry, "FileOption"))):
                continue
            kind = entry.findtext("FileType")
            if kind not in {"1", "2", "8"}:
                continue
            path = project_path(entry.findtext("FilePath"), suffix=kind)
            if kind == "2":
                if path != Path("MDK-ARM/startup_stm32f405xx.s"):
                    raise ValueError(f"No GNU mapping for {path}")
                path = GNU_STARTUP
            elif path.suffix != {"1": ".c", "8": ".cpp"}[kind]:
                raise ValueError(f"Keil file type and extension disagree: {path}")
            sources.append(path)
    sources.append(GNU_SUPPORT)
    if sources.count(GNU_STARTUP) != 1:
        raise ValueError(f"{profile}: expected one startup unit")
    stems = set()
    for path in sources:
        if path.stem.casefold() in stems:
            raise ValueError(f"{profile}: duplicate object {path.stem}.o")
        if not (ROOT / path).is_file():
            raise ValueError(f"Missing source: {path}")
        stems.add(path.stem.casefold())
    return flags, sources


def toolchain(directory):
    search = str(directory.resolve()) if directory is not None else None
    tools = {}
    for name in ("gcc", "g++", "as", "ld", "objcopy", "size", "nm"):
        exe = shutil.which(f"arm-none-eabi-{name}", path=search)
        if not exe:
            raise ValueError(f"arm-none-eabi-{name} not found. Set PATH or --toolchain-bin.")
        tools[name] = os.path.abspath(exe)
    if len({os.path.normcase(os.path.realpath(Path(exe).parent)) for exe in tools.values()}) != 1:
        raise ValueError("Arm programs in PATH come from different bin directories.")
    version = subprocess.check_output([tools["gcc"], "-dumpfullversion"], text=True).strip()
    if version != "14.2.1":
        raise ValueError(f"GCC {version} found. Install Arm GNU Toolchain 14.2.Rel1 (GCC 14.2.1).")
    banner = subprocess.check_output([tools["gcc"], "--version"], text=True).splitlines()[0]
    return tools, banner


def run(log, *args):
    command = [str(arg) for arg in args]
    display = subprocess.list2cmdline(command) if os.name == "nt" else shlex.join(command)
    print(f"$ {display}", file=log, flush=True)
    result = subprocess.run(command, cwd=ROOT, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, errors="replace")
    if result.stdout:
        print(result.stdout, end="", file=log, flush=True)
    if result.returncode:
        print(result.stdout, end="", file=sys.stderr)
        raise ValueError(f"{Path(command[0]).name} exited with code {result.returncode}.")
    if result.stdout:
        print(result.stdout, end="")
    return result.stdout


def build(profile, tools, banner):
    flags, sources = manifest(profile)
    directory = (OUT / profile).relative_to(ROOT)
    objects_dir = directory / "obj"
    (ROOT / objects_dir).mkdir(parents=True, exist_ok=True)
    outputs = {ext: directory / f"Diplom_F405_{profile}.{ext}"
               for ext in ("elf", "hex", "bin", "map")}
    for path in outputs.values():
        (ROOT / path).unlink(missing_ok=True)
    log_path = ROOT / directory / "build.log"
    print(f"[{profile}] {len(sources)} units")
    try:
        with log_path.open("w", encoding="utf-8") as log:
            print(banner, file=log)
            objects = []
            for source in sources:
                compiler, *language_flags = LANG[source.suffix]
                obj = objects_dir / (source.stem + ".o")
                run(log, tools[compiler], *FLAGS, *language_flags, *flags, "-c", source, "-o", obj)
                objects.append(obj)

            run(log, tools["gcc"], *CPU, "--specs=nano.specs", "--specs=nosys.specs",
                "-nostartfiles", "-T", "GNU/STM32F405xG_FLASH.ld",
                "-Wl,--gc-sections,--print-memory-usage,-z,noexecstack", "-Xlinker", "-Map",
                "-Xlinker", outputs["map"], *objects, "-o", outputs["elf"])
            undefined = run(log, tools["nm"], "--undefined-only", outputs["elf"])
            if undefined.strip():
                raise ValueError(f"{profile}: unresolved symbols")
            run(log, tools["size"], outputs["elf"])
            run(log, tools["objcopy"], "-O", "ihex", outputs["elf"], outputs["hex"])
            run(log, tools["objcopy"], "-O", "binary", outputs["elf"], outputs["bin"])
    except (ValueError, OSError):
        for path in outputs.values():
            (ROOT / path).unlink(missing_ok=True)
        print(f"Build log: {log_path}", file=sys.stderr)
        raise
    print(f"HEX: {ROOT / outputs['hex']}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", nargs="?", type=str.upper, default="ALL",
                        choices=(*PROFILES, "ALL-PROFILES"))
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--clean", action="store_true", help="clean selected output before building")
    mode.add_argument("--clean-only", action="store_true", help="remove selected output and exit")
    parser.add_argument("--toolchain-bin", type=Path, help="directory with arm-none-eabi executables")
    args = parser.parse_args()
    profiles = PROFILES if args.profile == "ALL-PROFILES" else (args.profile,)
    try:
        if args.clean or args.clean_only:
            for profile in profiles:
                directory = OUT / profile
                if directory.exists():
                    shutil.rmtree(directory)
            if args.clean_only:
                return 0
        tools, banner = toolchain(args.toolchain_bin)
        print(banner)
        for profile in profiles:
            build(profile, tools, banner)
    except (OSError, ValueError, ET.ParseError, subprocess.SubprocessError) as error:
        print(f"Error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
