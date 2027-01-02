"""Assemble a deployable, scope-relative site after the WASM link step."""
from hashlib import sha256
from pathlib import Path
import json
import shutil

root = Path(__file__).resolve().parent
out = root.parent / "build/web"
files = ["index.html", "update.html", "update.js", "manifest.webmanifest", "app.css", "controls.css",
         "worker.js", "codec.js", "app.js", "controls.js", "library.js",
         "canvas.js", "export.js", "licenses.txt", "icon-180.png", "icon-192.png", "icon-512.png"]
files += [str(f.relative_to(root)) for f in sorted((root / 'assets').glob('*')) if f.is_file()]
(out / "assets").mkdir(parents=True, exist_ok=True)
for name in files:
    shutil.copyfile(root / name, out / name)
files += ["engine.js", "engine.wasm"]
sw = (root / 'sw.js').read_text().replace('__PRECACHE__', json.dumps(files))
digest = sha256(sw.encode())
for name in files:
    digest.update((out / name).read_bytes())
(out / "sw.js").write_text(sw.replace('__BUILD__', digest.hexdigest()[:20]))
(out / ".nojekyll").touch()
print('PWA', digest.hexdigest()[:20], sum((out / name).stat().st_size for name in files), 'bytes')
