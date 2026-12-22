#!/usr/bin/env python3
"""Community registry (docs/registry).

  tools/registry.py build    zips the packs of docs/registry/sources and writes their size and
                             fingerprint in index.json
  tools/registry.py check    checks index.json and every pack in the repository (run by CI)
  tools/registry.py check --online    also downloads the packs hosted elsewhere and visits the pages
"""
import hashlib, io, json, pathlib, re, sys, urllib.request, zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent / "docs" / "registry"
SITE = "https://halfstarnetwork.github.io/Halfstar-Studio/registry/"
PROGRAMS = {".exe", ".dll", ".vst3", ".so", ".dylib", ".bat", ".cmd", ".ps1", ".msi", ".sh", ".com", ".scr", ".js", ".vbs", ".lnk", ".qml", ".mjs"}
KINDS = {"pack", "plugin", "vst"}
REQUIRED = ["id", "name", "author", "description", "kind"]


def zip_folder(folder):
    """The same files always give the same archive, so the fingerprint only changes with them."""
    data = io.BytesIO()
    with zipfile.ZipFile(data, "w", zipfile.ZIP_DEFLATED) as z:
        for f in sorted(p for p in folder.rglob("*") if p.is_file()):
            info = zipfile.ZipInfo(f"{folder.name}/{f.relative_to(folder).as_posix()}", (2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            z.writestr(info, f.read_bytes())
    return data.getvalue()


def check_archive(entry, data):
    errors = []
    if hashlib.sha256(data).hexdigest() != entry["sha256"]:
        errors.append("sha256 does not match the archive")
    if entry.get("size") != len(data):
        errors.append(f"size should be {len(data)}")
    names = zipfile.ZipFile(io.BytesIO(data)).namelist()
    for n in names:
        parts = pathlib.PurePosixPath(n).parts
        if n.startswith("/") or "\\" in n or ":" in n or ".." in parts:
            errors.append(f"unsafe name: {n}")
        if entry["kind"] == "pack" and pathlib.PurePosixPath(n.lower()).suffix in PROGRAMS:
            errors.append(f"a pack may not hold a program: {n}")
    wanted = [f"{entry['id']}.hsplugin", f"{entry['id']}/{entry['id']}.hsplugin"]
    found = [n for n in names if n in wanted]
    if not found:
        return errors + [f"{wanted[1]} is missing"]
    descriptor = json.loads(zipfile.ZipFile(io.BytesIO(data)).read(found[0]))
    if descriptor.get("Name") != entry["id"]:
        errors.append("Name in the descriptor differs from the id")
    if descriptor.get("Version") != entry.get("version"):
        errors.append("Version in the descriptor differs from the list")
    if entry["kind"] == "pack" and descriptor.get("Type", "Content") != "Content":
        errors.append("a pack must have the type Content")
    return errors


def fetch(url):
    request = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0 (Halfstar Studio registry check)"})
    with urllib.request.urlopen(request, timeout=30) as r:
        return r.read()


def main():
    index_path = ROOT / "index.json"
    index = json.loads(index_path.read_text("utf-8"))
    if "build" in sys.argv:
        (ROOT / "packs").mkdir(exist_ok=True)
        for e in index["entries"]:
            source = ROOT / "sources" / e["id"]
            if not source.is_dir():
                continue
            data = zip_folder(source)
            (ROOT / "packs" / f"{e['id']}.zip").write_bytes(data)
            e.update(url=f"{SITE}packs/{e['id']}.zip", size=len(data), sha256=hashlib.sha256(data).hexdigest(),
                     version=json.loads((source / f"{e['id']}.hsplugin").read_text("utf-8"))["Version"])
        index_path.write_text(json.dumps(index, indent=2, ensure_ascii=False) + "\n", "utf-8")

    problems, seen = [], set()
    if index.get("format") != "halfstar-registry":
        problems.append("format must be halfstar-registry")
    for e in index["entries"]:
        name = e.get("id", "?")
        errors = [f"{k} is missing" for k in REQUIRED if not e.get(k)]
        if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_-]{1,63}", name): errors.append("id: letters, digits, - and _ only")
        if name.lower() in seen: errors.append("id used twice")
        seen.add(name.lower())
        if e.get("kind") not in KINDS: errors.append("kind must be pack, plugin or vst")
        for k in ("url", "page"):
            if e.get(k) and not e[k].startswith("https://"): errors.append(f"{k} must start with https://")
        if e.get("url"):
            if not e.get("license"): errors.append("license is missing")
            if not re.fullmatch(r"[0-9a-f]{64}", e.get("sha256", "")): errors.append("sha256 is missing")
            elif e["url"].startswith(SITE):
                errors += check_archive(e, (ROOT / e["url"][len(SITE):]).read_bytes())
            elif "--online" in sys.argv:
                errors += check_archive(e, fetch(e["url"]))
        elif not e.get("page"): errors.append("needs a url or a page")
        if "--online" in sys.argv and e.get("page"):
            try: fetch(e["page"])
            except Exception as x: print(f"note: {name}: {e['page']}: {x}")   # some sites refuse robots
        problems += [f"{name}: {x}" for x in errors]
    print("\n".join(problems) or f"{len(index['entries'])} entries, all good")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
