"""Check source paths and project membership for each Keil 4 target."""
import pathlib
import xml.etree.ElementTree as ET

root = pathlib.Path(__file__).resolve().parents[1]
project = root / "MDK-ARM/Diplom_F405.uvproj"
targets = ET.parse(project).findall("./Targets/Target")
assert len(targets) == 4, "Expected four Keil targets"
outputs = set()
for target in targets:
    name = target.findtext("TargetName")
    output = target.findtext(".//TargetCommonOption/OutputDirectory")
    assert output and output not in outputs, (name, output)
    outputs.add(output)
    sources = []
    for group in target.findall("./Groups/Group"):
        for file in group.findall("./Files/File"):
            path = project.parent / file.findtext("FilePath").replace("\\", "/")
            assert path.is_file(), (name, path)
            assert "tests" not in path.parts, (name, path)
            sources.append(path.resolve())
    assert len(set(sources)) == len(sources), name
    for module in ("app.cpp", "board.c", "cli.cpp", "protocol.cpp", "can_bus.cpp",
                   "serial_io.cpp", "Spi.cpp", "I2c.cpp", "benchmark.cpp"):
        assert any(p.name == module for p in sources), (name, module)
    paths = target.findtext(".//Cads/VariousControls/IncludePath")
    for item in paths.split(";"):
        assert (project.parent / item.strip().replace("\\", "/")).is_dir(), (name, item)
    print(name, len(sources), "source paths OK")
