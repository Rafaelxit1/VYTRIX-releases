#!/usr/bin/env python3
"""Gera VYTRIX-win-x64.zip + release-manifest.json a partir da pasta Dist/VYTRIX.

O SHA-256 e o tamanho são calculados sobre o ficheiro realmente criado (nunca preenchidos à mão).
Uso: make_release_package.py --dist Dist/VYTRIX --version 0.2.0 --out Dist/Release [--notes-file notas.md]
"""
import argparse, hashlib, json, os, re, struct, sys, zipfile

REQUIRED = ["VYTRIX.exe", "VytrixService.exe", "VytrixRecovery.exe", "VYTRIXUpdater.exe", "Qt6Core.dll"]
SEMVER = re.compile(r"^(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)(-[0-9A-Za-z.-]+)?$")
SKIP_SUFFIXES = (".pdb", ".vytrix-old", ".vytrix-new", ".ilk", ".exp", ".lib")


def is_x64_pe(path):
    with open(path, "rb") as f:
        head = f.read(0x40)
        if len(head) < 0x40 or head[:2] != b"MZ":
            return False
        (pe,) = struct.unpack_from("<I", head, 0x3C)
        f.seek(pe)
        sig = f.read(6)
        return len(sig) == 6 and sig[:4] == b"PE\0\0" and struct.unpack("<H", sig[4:6])[0] == 0x8664


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dist", required=True)
    ap.add_argument("--version", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--notes-file")
    ap.add_argument("--package-name", default="VYTRIX-win-x64.zip")
    a = ap.parse_args()

    if not SEMVER.match(a.version):
        sys.exit(f"Versão inválida: {a.version}")
    dist = os.path.abspath(a.dist)
    if not os.path.isdir(dist):
        sys.exit(f"Pasta não encontrada: {dist}")
    for name in REQUIRED:
        p = os.path.join(dist, name)
        if not os.path.isfile(p):
            sys.exit(f"Ficheiro obrigatório em falta: {name}")
        if name.lower().endswith((".exe", ".dll")) and not is_x64_pe(p):
            sys.exit(f"{name} não é um executável Windows x64")

    os.makedirs(a.out, exist_ok=True)
    pkg = os.path.join(a.out, a.package_name)
    if os.path.exists(pkg):
        os.remove(pkg)

    files = []
    for root, _, names in os.walk(dist):
        for n in names:
            full = os.path.join(root, n)
            rel = os.path.relpath(full, dist).replace(os.sep, "/")
            if rel.lower().endswith(SKIP_SUFFIXES):
                continue
            files.append((rel, full))
    files.sort(key=lambda t: t[0].lower())
    if len({r.lower() for r, _ in files}) != len(files):
        sys.exit("Há nomes de ficheiro duplicados (sem distinguir maiúsculas)")

    with zipfile.ZipFile(pkg, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for rel, full in files:
            info = zipfile.ZipInfo(rel, date_time=(2020, 1, 1, 0, 0, 0))   # reprodutível
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o100644 << 16
            with open(full, "rb") as f:
                z.writestr(info, f.read())

    sha = hashlib.sha256()
    with open(pkg, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            sha.update(chunk)

    notes = ""
    if a.notes_file and os.path.isfile(a.notes_file):
        notes = open(a.notes_file, encoding="utf-8").read().strip()[:8000]
    manifest = {
        "version": a.version,
        "tag": "v" + a.version,
        "platform": "windows-x64",
        "package": a.package_name,
        "size": os.path.getsize(pkg),
        "sha256": sha.hexdigest(),
        "releaseNotes": notes,
    }
    with open(os.path.join(a.out, "release-manifest.json"), "w", encoding="utf-8") as f:
        json.dump(manifest, f, ensure_ascii=False, indent=2)
    print(f"{a.package_name}: {len(files)} ficheiros, {manifest['size']} bytes, sha256 {manifest['sha256']}")


if __name__ == "__main__":
    main()
