"""Check the projects as Keil sees them on case-insensitive Windows."""
from pathlib import Path
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
MDK = ROOT / "MDK-ARM"
PROFILES = {
    "ALL": set(),
    "BASE": {"DIPLOM_BASE_ONLY", "DIPLOM_NO_ASCON"},
    "HMAC": {"DIPLOM_NO_ASCON"},
    "ASCON": {"DIPLOM_ASCON_ONLY"},
}
TYPES = {".c": "1", ".s": "2", ".cpp": "8"}
PROJECTS = {name: f"Diplom_F405_{name}" for name in PROFILES}
PROJECTS["ALL"] = "Diplom_F405"
RETIRED = {ROOT / "Application/Sync/Spi.cpp", ROOT / "Application/Sync/I2c.cpp"}


def require(condition, message):
    if not condition:
        raise SystemExit(message)


def app_sources():
    return {
        p.resolve() for p in (ROOT / "Application").rglob("*")
        if p.suffix in TYPES and "tests" not in p.relative_to(ROOT).parts and p not in RETIRED
    }


def check_project(profile, flags):
    project = MDK / f"{PROJECTS[profile]}.uvproj"
    targets = ET.parse(project).findall("./Targets/Target")
    require(len(targets) == 1, f"{project}: expected one target")
    target = targets[0]
    require(target.findtext("TargetName") == profile, f"{project}: target name")
    arm = target.find("./TargetOption/TargetArmAds")
    common = target.find("./TargetOption/TargetCommonOption")
    require(arm.findtext("ArmAdsMisc/useUlib") == "0", f"{profile}: MicroLIB")
    require(common.findtext("OutputDirectory") == f"Build_{profile}\\"
            and common.findtext("OutputName") == f"Diplom_F405_{profile}"
            and common.findtext("CreateHexFile") == "1", f"{profile}: outputs")
    cads = arm.find("Cads/VariousControls")
    require(set(cads.findtext("Define").split(",")) ==
            {"USE_HAL_DRIVER", "STM32F405xx", "DIPLOM_BOARD_MARKERS"} | flags,
            f"{profile}: defines")
    for item in cads.findtext("IncludePath").split(";"):
        require((MDK / item.strip().replace("\\", "/")).is_dir(),
                f"{profile}: missing include directory {item}")
    link = arm.find("LDads")
    require(link.findtext("useFile") == "0"
            and all(not link.findtext(f) for f in ("LinkerInputFile", "IncludeLibs", "Misc")),
            f"{profile}: external linker inputs or switches")
    for phase in ("BeforeCompile", "BeforeMake", "AfterMake"):
        for setting in common.findall(f"{phase}/*"):
            if setting.tag.startswith("RunUserProg"):
                require(setting.text == "0", f"{profile}: custom build command")

    paths, objects, groups = set(), set(), set()
    settings_entries = []
    units = set()
    for group in target.findall("./Groups/Group"):
        group_name = group.findtext("GroupName")
        require(group_name not in groups, f"{profile}: duplicate group {group_name}")
        groups.add(group_name)
        group_flags = group.findtext("GroupOption/GroupArmAds/Cads/VariousControls/MiscControls", "")
        for parent in (group, *group.findall("Files/File")):
            for node in parent.findall("./*/CommonProperty/IncludeInBuild"):
                require(node.text != "0", f"{profile}: excluded entry in {group_name}")
        for entry in group.findall("Files/File"):
            raw = entry.findtext("FilePath")
            path = (MDK / raw.replace("\\", "/")).resolve()
            require(path.is_relative_to(ROOT) and path.is_file(), f"{profile}: invalid path {raw}")
            key = path.as_posix().casefold()
            require(key not in paths, f"{profile}: duplicate path {raw}")
            paths.add(key)
            settings_entries.append((group_name, raw, entry.findtext("FileType")))
            suffix = path.suffix.lower()
            if suffix not in TYPES:
                require(suffix in {".h", ".hpp"}, f"{profile}: unexpected input {raw}")
                continue
            require(entry.findtext("FileType") == TYPES[suffix] and
                    entry.findtext("FileName") == path.name, f"{profile}: file type or name {raw}")
            stem = path.stem.casefold()
            require(stem not in objects, f"{profile}: object name collision {stem}.o")
            objects.add(stem)
            units.add(path)
            if suffix == ".cpp":
                require(set(group_flags.split()) == {"--no_exceptions", "--no_rtti"},
                        f"{profile}: invalid C++ flags in {raw}")
            elif suffix == ".c":
                require(group_flags == "--c99", f"{profile}: missing C99 in {raw}")

    options = ET.parse(project.with_suffix(".uvopt"))
    require([e.text for e in options.findall("./Target/TargetName")] == [profile],
            f"{profile}: mismatched options target")
    require([(g.findtext("GroupName"), f.findtext("PathWithFileName"), f.findtext("FileType"))
             for g in options.findall("./Group") for f in g.findall("./File")] ==
            settings_entries, f"{profile}: .uvopt sources differ")
    return units


def main():
    require({p.stem for p in MDK.glob("*.uvproj")} ==
            set(PROJECTS.values()), "unexpected Keil project")
    all_app = app_sources()
    platform = None
    for name, flags in PROFILES.items():
        units = check_project(name, flags)
        crypto = ROOT / "Application/Crypto"
        exclude = {"BASE": crypto, "HMAC": crypto / "ascon"}.get(name)
        expected = {p for p in all_app if exclude is None or not p.is_relative_to(exclude)}
        require({p for p in units if p.is_relative_to(ROOT / "Application")} == expected,
                f"{name}: application sources differ")
        common = {p for p in units if not p.is_relative_to(ROOT / "Application")}
        if platform is None:
            platform = common
        require(platform == common and (MDK / "startup_stm32f405xx.s") in common,
                f"{name}: platform sources differ")
        print(f"{name}: {len(units)} unique objects, source lists and options OK")


if __name__ == "__main__":
    main()
