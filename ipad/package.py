"""Assemble a self-contained iPad app playground from the shared sources."""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
from shutil import copyfile
import sys

base = Path(__file__).resolve().parent
core = base.parent / 'core'
target = Path(sys.argv[1]).resolve() if len(sys.argv)>1 else base.parent / 'build' / 'iPad'
package = target / 'DigitalDarkroom.swiftpm'
manifest = base / 'Package.swift'
files = {Path('Package.swift'): manifest}
for path in [*sorted((base / 'App').glob('*.swift')), base / 'Engine/Bridge.cpp', base / 'Engine/include/Darkroom.h']:
    files[path.relative_to(base)] = path
for path in [core / 'geometry.cpp', core / 'render.cpp', *sorted(core.glob('*.hpp'))]:
    files[Path('Engine/core') / path.name] = path
assert all(p.is_file() for p in files.values())
assert (base / "App/DarkroomApp.swift").is_file()
for dest, src in files.items():
    result = package / dest
    result.parent.mkdir(parents=True, exist_ok=True)
    copyfile(src, result)
archive = target / 'DigitalDarkroom.swiftpm.zip'
with ZipFile(archive, 'w', compression=ZIP_DEFLATED) as z:
    for dest in files:
        z.write(package / dest, Path(package.name) / dest)
with ZipFile(archive) as z:
    assert z.testzip() is None
    for dest, src in files.items():
        assert z.read(str(Path(package.name) / dest)) == src.read_bytes()
print(archive, archive.stat().st_size, 'bytes')
