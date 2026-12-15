#!/usr/bin/env python3
import pathlib, sys

root = pathlib.Path(__file__).resolve().parent.parent
ui = root / "ui"
out = root / "src" / "ui_bundle.hpp"

html = (ui / "index.html").read_text(encoding="utf-8")
css = (ui / "styles.css").read_text(encoding="utf-8")
js = (ui / "app.js").read_text(encoding="utf-8")

html = html.replace('<link rel="stylesheet" href="styles.css" />', f"<style>\n{css}\n</style>")
html = html.replace('<script src="app.js"></script>', f"<script>\n{js}\n</script>")

data = html.encode("utf-8")
lines = [
    "#pragma once",
    "#include <cstddef>",
    "#include <string>",
    "namespace tarn {",
    "inline const unsigned char kUiHtmlBytes[] = {",
]
for i in range(0, len(data), 20):
    chunk = ",".join(str(b) for b in data[i : i + 20])
    lines.append(f"  {chunk},")
lines.append("  0")
lines.append("};")
lines.append(
    f"inline std::string get_embedded_ui_html() {{ return std::string(reinterpret_cast<const char*>(kUiHtmlBytes), {len(data)}); }}"
)
lines.append("} // namespace tarn\n")

out.write_text("\n".join(lines), encoding="utf-8")
print(f"Generated {out} ({len(data)} bytes embedded)")
