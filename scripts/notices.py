"""Generate disclosure from the locked dependency graph and copy license texts."""

import subprocess, json, pathlib

root = pathlib.Path("docs/licenses")
root.mkdir(exist_ok=True)
packages = json.loads(
    subprocess.check_output(["cargo", "metadata", "--locked", "--format-version", "1"])
)["packages"]
out = [
    "# Зависимости CyberNet",
    "",
    "В таблице учтены зависимости сборки и условные пакеты Cargo.lock. Qt 6 Widgets, Core, Gui, SVG и в Linux также Network загружаются динамически из каталога приложения в Windows и из системы в Linux (LGPL-3.0 или коммерческая лицензия Qt). В Linux используется системная glibc (LGPL-2.1+), libstdc++ (GPL с GCC Runtime Library Exception). Системные утилиты запускаются отдельно. curl использует curl license, GLib и libsecret — LGPL-2.1+, ZBar — LGPL-2.1+. Шрифты предоставляет ОС.",
    "",
    "Ядро [sing-box](https://github.com/SagerNet/sing-box/tree/v1.14.9) работает отдельным процессом и имеет лицензию GPL-3.0-or-later. Исходный архив CyberNet содержит сценарий scripts/build-core.sh для сборки ядра и уведомления docs/core-notices. При распространении ядра предоставьте соответствующие исходники согласно GPL.",
    "",
    "| Cargo | Версия | Лицензия SPDX |",
    "|---|---|---|",
]
for p in sorted(packages, key=lambda x: x["name"]):
    if not p["source"]:
        continue
    name = p["name"]
    v = p["version"]
    out.append(
        f"| [{name}](https://crates.io/crates/{name}/{v}) | {v} | {p['license']} |"
    )
    folder = pathlib.Path(p["manifest_path"]).parent
    texts = [
        f
        for f in folder.iterdir()
        if f.is_file()
        and f.name.lower().startswith(
            ("authors", "license", "licence", "copying", "notice", "copyright")
        )
    ]
    if not texts:
        print("no local license text", name)
    for f in texts:
        (root / f"{name}-{v}-{f.name}").write_bytes(f.read_bytes())
pathlib.Path("docs/DEPENDENCIES.md").write_text("\n".join(out) + "\n")

out_path = pathlib.Path("docs/DEPENDENCIES.md")
with out_path.open("a") as doc:
    doc.write(pathlib.Path("docs/windows-licenses.md").read_text())
