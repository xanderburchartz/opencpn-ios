#!/usr/bin/env python3
"""Check the interface terms in the quick start.

Every bold term in docs/handleiding/<lang>/*.md must be in glossary.tsv for that
language (a path "A › B" is checked part by part). Terms still marked [[...]] are
listed as open. With --po <OpenCPN source dir>, the glossary entries with source "po"
are also compared with the OpenCPN translation files.

Usage: check_terms.py [--po /path/to/OpenCPN] [lang ...]
Exit code 1 when a term is unknown or differs from the .po files.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LANGS = ["en", "nl", "es", "fr", "de", "sv", "it"]
PO_NAMES = {"nl": "nl_NL", "es": "es_ES", "fr": "fr_FR", "de": "de_DE", "sv": "sv_SE", "it": "it_IT"}


def load_glossary():
    rows = []
    for line in (ROOT / "tools" / "glossary.tsv").read_text(encoding="utf-8").splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        rows.append(line.split("\t"))
    header, rows = rows[0], rows[1:]
    return [dict(zip(header, r)) for r in rows]


def load_po(path):
    entries = {}
    if not path.exists():
        return entries
    for block in path.read_text(encoding="utf-8").split("\n\n"):
        if "#, fuzzy" in block:
            continue
        mid = re.search(r'^msgid ((?:".*"\n?)+)', block, re.M)
        mstr = re.search(r'^msgstr ((?:".*"\n?)+)', block, re.M)
        if mid and mstr:
            join = lambda s: "".join(re.findall(r'"(.*)"', s)).replace('\\"', '"')
            entries[join(mid.group(1))] = join(mstr.group(1))
    return entries


def bare(s):
    """A button text as the iOS layer shows it: no trailing dots or spaces, no '&'."""
    return re.sub(r"[\s.…;:]+$", "", s.replace("&&", "&").replace("&", ""))


def main(argv):
    po_dir = None
    if "--po" in argv:
        i = argv.index("--po")
        po_dir = Path(argv[i + 1])
        argv = argv[:i] + argv[i + 2:]
    langs = argv or LANGS
    glossary = load_glossary()
    errors = 0

    for lang in langs:
        known = {row[lang] for row in glossary if row.get(lang)}
        open_terms = set()
        for page in sorted((ROOT / lang).glob("*.md")):
            text = page.read_text(encoding="utf-8")
            for term in re.findall(r"\*\*(.+?)\*\*", text):
                parts = [term] if term in known else term.split(" › ")
                for part in parts:
                    if part.startswith("[[") and part.endswith("]]"):
                        open_terms.add(part)
                    elif part not in known:
                        print(f"{lang}/{page.name}: unknown term '{part}'")
                        errors += 1
            for marker in re.findall(r"\[\[[^\]]+\]\]", text):
                open_terms.add(marker)
        if open_terms:
            print(f"{lang}: {len(open_terms)} open: " + ", ".join(sorted(open_terms)))

        if po_dir and lang in PO_NAMES:
            po = load_po(po_dir / "po" / f"opencpn_{PO_NAMES[lang]}.po")
            po.update(load_po(po_dir / "plugins" / "chartdldr_pi" / "po" / f"{PO_NAMES[lang]}.po"))
            for row in glossary:
                if row["source"] != "po" or row[lang].startswith("[["):
                    continue
                candidates = {bare(v) for k, v in po.items() if bare(k) == row["en"] and v}
                if candidates and bare(row[lang]) not in candidates:
                    print(f"{lang}: glossary '{row['en']}' = '{row[lang]}', .po has {sorted(candidates)}")
                    errors += 1
    print("errors:", errors)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
