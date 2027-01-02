"""Assemble a deployable, scope-relative site after the WASM link step."""
from hashlib import sha256
from pathlib import Path
import json
import re
import shutil

root = Path(__file__).resolve().parent
out = root.parent / "build/web"
files = ["index.html", "update.html", "update.js", "manifest.webmanifest", "app.css", "controls.css",
         "worker.js", "codec.js", "app.js", "controls.js", "library.js",
         "canvas.js", "export.js", "licenses.txt", "icon-180.png", "icon-192.png", "icon-512.png"]
files += [str(f.relative_to(root)) for f in sorted((root / 'assets').glob('*')) if f.is_file()]
cmake = (root.parent / 'CMakeLists.txt').read_text()
release = re.search(r'project\(DigitalDarkroom VERSION (\d+\.\d+\.\d+)', cmake)[1]
# Older workers ignore query strings. Give both update resources new paths.
page, script = f'update-{release}.html', f'update-{release}.js'
(out / "assets").mkdir(parents=True, exist_ok=True)
for name in files:
    if name in ('index.html', 'app.js', 'update.js'):
        (out / name).write_text((root / name).read_text().replace('__RELEASE__', release))
    elif name == 'update.html':
        (out / name).write_text((root / name).read_text().replace('./update.js', './' + script))
    else:
        shutil.copyfile(root / name, out / name)
shutil.copyfile(out / 'update.html', out / page)
shutil.copyfile(out / 'update.js', out / script)
files += [page, script, "engine.js", "engine.wasm"]
assets = {name: sha256((out / name).read_bytes()).hexdigest() for name in files}
sw = (root / 'sw.js').read_text().replace('__PRECACHE__', json.dumps(assets)).replace('__RELEASE__', release)
build = sha256(sw.encode()).hexdigest()[:20]
(out / "sw.js").write_text(sw.replace('__BUILD__', build))
(out / ".nojekyll").touch()
print('PWA', release, build, sum((out / name).stat().st_size for name in files), 'bytes')
