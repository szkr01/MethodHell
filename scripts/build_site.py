#!/usr/bin/env python3
"""Build the dependency-free GitHub Pages site from the user-facing reference and examples."""
from pathlib import Path
import hashlib
import json
import re
import shutil
import sys

root = Path(__file__).resolve().parents[1]
dest = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else root / "build/site"
dest.mkdir(parents=True, exist_ok=True)
for p in (root / "site").iterdir():
    if p.is_file():
        shutil.copyfile(p, dest / p.name)

reference = (root / "docs/reference.md").read_text(encoding="utf-8")
parts = re.split(r"^## (\d+)\. (.+)$", reference, flags=re.M)
sections = [{"id": f"ref-{parts[i]}", "number": int(parts[i]), "title": parts[i+1],
             "markdown": parts[i+2].strip()} for i in range(1, len(parts), 3)]

ref = root / "examples/reference"
labels = {
    "01_literals": "リテラルとコメント", "02_bindings": "束縛と分解", "03_static_functions": "静的関数",
    "04_recursive_lambda": "再帰ラムダ", "05_declarations": "宣言と Record", "06_named_recursion": "名前付き再帰",
    "07_generics": "ジェネリクス", "08_integer": "整数", "09_float": "浮動小数点", "10_bool": "真偽値",
    "11_string": "文字列", "12_io": "標準入出力", "13_array_construction": "配列の生成",
    "14_array_mutation": "配列の更新", "15_array_iteration": "配列の反復", "16_tuple": "タプル",
    "17_cell_and_copy": "Cell・別名・複製", "18_option_result": "Option・Result", "19_control_flow": "制御構造",
    "20_math": "math モジュール", "21_collections": "collections モジュール", "22_regions": "領域と寿命",
    "23_modules": "モジュールと公開型", "24_type_signatures": "複合型シグネチャ",
}
examples = []
for p in sorted(ref.rglob("*.hell")):
    source = p.read_text(encoding="utf-8")
    if p.parent.name == "lib":
        continue
    headers = {}
    for line in source.splitlines():
        m = re.match(r"^// (stdout|stdin|error): (.+)$", line)
        if m:
            headers[m[1]] = m[2]
    code = re.sub(r"^// (?:stdout|stdin|error): .+\n", "", source, flags=re.M)
    description = next((line[3:] for line in code.splitlines() if line.startswith("// ")), "")
    negative = p.parent.name == "negative"
    examples.append({"id": ("negative-" if negative else "") + p.stem, "title": labels.get(p.stem, p.stem),
                     "description": description, "path": p.relative_to(root).as_posix(), "source": code,
                     "input": json.loads(headers.get("stdin", '""')), "output": json.loads(headers.get("stdout", '""')),
                     "kind": headers.get("error", "example")})
for stem, title, input_ in [
    ("abc478_c", "ABC478 C · Sort Subarray", "9 6\n1 4 1 4 2 1 3 5 6\n"),
    ("abc478_e", "ABC478 E · lt and le", "7 8\n0 1 4\n0 2 6\n0 3 2\n1 3 5\n0 4 1\n0 4 3\n1 5 7\n0 6 7\n"),
]:
    p = root / "examples" / (stem + ".hell")
    examples.append({"id": stem, "title": title, "description": "競技プログラミングの実例", "path": p.relative_to(root).as_posix(),
                     "source": p.read_text(encoding="utf-8"), "input": input_, "kind": "contest"})
libraries = {"lib." + p.stem: p.read_text(encoding="utf-8") for p in sorted((ref / "lib").glob("*.hell"))}
data = {"sections": sections, "examples": examples, "libraries": libraries}
(dest / "content.json").write_text(json.dumps(data, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")
# Give all interconnected static assets the same content-derived cache key.
assets = ("style.css", "app.mjs", "worker.mjs", "engine.mjs", "completion.mjs", "playground-tabs.mjs", "content.json", "icon.svg")
version = hashlib.sha256(b"".join((dest / name).read_bytes() for name in assets)).hexdigest()[:16]
for name in ("index.html", "app.mjs", "worker.mjs"):
    path = dest / name
    source = path.read_text(encoding="utf-8")
    for asset in assets:
        source = source.replace("./" + asset, "./" + asset + "?v=" + version)
    path.write_text(source, encoding="utf-8")
(dest / ".nojekyll").touch()
print(f"Built {dest}: {len(sections)} reference chapters, {len(examples)} examples")
