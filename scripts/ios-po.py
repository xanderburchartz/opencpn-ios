#!/usr/bin/env python3
"""Catalogue of the iOS layer (app/i18n/<lang>.po) from the texts in app/ios.

Collects every IosText("en", "nl"), Tr("en", "nl"), QTr("en", "nl") and ocpnios_Tr("en", "nl") in
app/ios, and writes app/i18n/opencpn-ios.pot and one .po per language. A text that
OpenCPN's own catalogue (upstream/OpenCPN/po) already translates is left out: the app
finds it there (ios_tr.cpp looks in opencpn-ios first, then in opencpn). Translations
already in a .po are kept; new texts get the Dutch from the code (nl) or the
translation from app/i18n/terms.tsv (en, nl, es, fr, de, sv, it, tab separated).

Run from the repository root: python3 scripts/ios-po.py

With --check nothing is written: it lists the texts of app/ios that have no translation in
a language, or that the catalogues do not have yet, and exits with 1 if there are any.
Needs OpenCPN's catalogue in upstream/OpenCPN/po (scripts/fetch-upstream.sh).
"""
import csv
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LANGS = {"nl": "nl_NL", "es": "es_ES", "fr": "fr_FR", "de": "de_DE", "sv": "sv_SE", "it": "it_IT"}
CALL = re.compile(
    r'\b(?:IosText|Tr|QTr|T|N_T|ocpnios_Tr)\(\s*"((?:[^"\\]|\\.)*)"\s*,\s*(?:u8)?"((?:[^"\\]|\\.)*)"\s*\)'
    # options_ios.cpp: the subjects of Settings, add("en", "nl", symbol, colour, pages).
    r'|\badd\(\s*"((?:[^"\\]|\\.)*)"\s*,\s*"((?:[^"\\]|\\.)*)"\s*,')


# ocpnios_TrC("context", "en", "nl" or nullptr).
CTX = re.compile(
    r'\bocpnios_TrC\(\s*"([^"]*)"\s*,\s*"((?:[^"\\]|\\.)*)"\s*,'
    r'\s*(?:(?:u8)?"((?:[^"\\]|\\.)*)"|nullptr)\s*\)')


def po_read(path):
    out = {}
    if not os.path.exists(path):
        return out
    msgid = msgstr = None
    mode = None
    ctx = None
    for line in open(path, encoding="utf-8"):
        line = line.rstrip("\n")
        if line.startswith("msgctxt "):
            if msgid is not None:
                out[msgid] = msgstr
                msgid = None
            ctx = eval(line[8:])
        elif line.startswith("msgid "):
            if msgid is not None:
                out[msgid] = msgstr
            msgid, msgstr, mode = eval(line[6:]), "", "id"
            if ctx is not None:
                msgid, ctx = ctx + "\x04" + msgid, None
        elif line.startswith("msgstr "):
            msgstr, mode = eval(line[7:]), "str"
        elif line.startswith('"') and mode:
            if mode == "id":
                msgid += eval(line)
            else:
                msgstr += eval(line)
    if msgid is not None:
        out[msgid] = msgstr
    return out


def esc(s):
    return s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n")


def msgid_lines(key):
    if "\x04" in key:
        ctx, msgid = key.split("\x04", 1)
        return f'msgctxt "{esc(ctx)}"\nmsgid "{esc(msgid)}"\n'
    return f'msgid "{esc(key)}"\n'


def unesc(s):
    return bytes(s, "utf-8").decode("unicode_escape").encode("latin-1").decode("utf-8")


def main():
    check = "--check" in sys.argv[1:]
    if not os.path.isdir(os.path.join(ROOT, "upstream/OpenCPN/po")):
        # Without OpenCPN's catalogue every core word would count as our own.
        print("upstream/OpenCPN/po not found: run scripts/fetch-upstream.sh", file=sys.stderr)
        return 2
    texts = {}
    for f in sorted(glob.glob(os.path.join(ROOT, "app/ios/*.cpp")) +
                    glob.glob(os.path.join(ROOT, "app/ios/*.mm"))):
        for m in CALL.finditer(open(f, encoding="utf-8").read()):
            en = unesc(m.group(1) if m.group(1) is not None else m.group(3))
            nl = unesc(m.group(2) if m.group(2) is not None else m.group(4))
            texts.setdefault(en, {"nl": nl, "files": set()})["files"].add(os.path.basename(f))
        src = open(f, encoding="utf-8").read()
        # ocpnios_TrC("context", "en", "nl"): a word with a meaning of its own here.
        for m in CTX.finditer(src):
            key = unesc(m.group(1)) + "\x04" + unesc(m.group(2))
            entry = texts.setdefault(key, {"nl": unesc(m.group(3) or ""), "files": set()})
            entry["files"].add(os.path.basename(f))
        # _("...") of the iOS layer itself: only those OpenCPN's catalogue lacks (below);
        # their Dutch from OpenCPN's nl catalogue or terms.tsv.
        for m in re.finditer(r'\b_\(\s*"((?:[^"\\]|\\.)*)"\s*\)', src):
            en = unesc(m.group(1))
            texts.setdefault(en, {"nl": "", "files": set()})["files"].add(os.path.basename(f))
        # Tables of texts: the short titles (window_fit.cpp, {"msgid", "en", "nl"}) and the
        # plugins' names and lines (plugin_rows_ios.cpp, {"Key", {"en", "nl", "line", "regel"}).
        for m in re.finditer(r'^\s*\{"[^"]+", "([^"]+)", "([^"]+)"\},\s*$', src, re.M):
            texts.setdefault(m.group(1), {"nl": m.group(2), "files": set()})["files"].add(os.path.basename(f))
        for m in re.finditer(r'\{"[^"]+", \{"([^"]*)", "([^"]*)", "([^"]*)", "([^"]*)"', src):
            for en, nl in ((m.group(1), m.group(2)), (m.group(3), m.group(4))):
                if en:
                    texts.setdefault(en, {"nl": nl, "files": set()})["files"].add(os.path.basename(f))
    core = {}
    for lang, full in LANGS.items():
        core[lang] = po_read(os.path.join(ROOT, f"upstream/OpenCPN/po/opencpn_{full}.po"))
    terms = {}
    tsv = os.path.join(ROOT, "app/i18n/terms.tsv")
    if os.path.exists(tsv):
        for row in csv.reader(open(tsv, encoding="utf-8"), delimiter="\t"):
            if row and row[0] and not row[0].startswith("#"):
                terms[row[0]] = dict(zip(["nl", "es", "fr", "de", "sv", "it"], row[1:7]))
    os.makedirs(os.path.join(ROOT, "app/i18n"), exist_ok=True)
    # A text with a context (ocpnios_TrC) is always ours: its key is "context\x04msgid".
    own = sorted(en for en in texts if "\x04" in en or not all(core[l].get(en) for l in LANGS))
    head = ('msgid ""\nmsgstr ""\n"Project-Id-Version: opencpn-ios\\n"\n'
            '"PO-Revision-Date: 2026-11-29 00:00+0100\\n"\n"Last-Translator: OpenCPN for iOS\\n"\n'
            '"Language-Team: OpenCPN for iOS\\n"\n"Language: {lang}\\n"\n"MIME-Version: 1.0\\n"\n'
            '"Content-Type: text/plain; charset=UTF-8\\n"\n"Content-Transfer-Encoding: 8bit\\n"\n\n')
    stale = []

    def put(path, content):
        if check:
            cur = open(path, encoding="utf-8").read() if os.path.exists(path) else ""
            if cur != content:
                stale.append(os.path.relpath(path, ROOT))
        else:
            with open(path, "w", encoding="utf-8") as f:
                f.write(content)

    pot = [head.format(lang="")]
    for en in own:
        pot.append(f'#: {", ".join(sorted(texts[en]["files"]))}\n{msgid_lines(en)}msgstr ""\n\n')
    put(os.path.join(ROOT, "app/i18n/opencpn-ios.pot"), "".join(pot))
    missing = {}
    for lang in LANGS:
        path = os.path.join(ROOT, f"app/i18n/{lang}.po")
        old = po_read(path)
        po = [head.format(lang=lang)]
        for en in own:
            plain = en.split("\x04")[-1]
            # A text with a context: not OpenCPN's word for it (that is another meaning).
            tr = old.get(en) or terms.get(plain, {}).get(lang) or (
                core[lang].get(en) if "\x04" not in en else "") or ""
            if not tr and lang == "nl":
                tr = texts[en]["nl"]
            if not tr:
                missing.setdefault(lang, []).append(en)
            po.append(f'#: {", ".join(sorted(texts[en]["files"]))}\n'
                      f'{msgid_lines(en)}msgstr "{esc(tr)}"\n\n')
        put(path, "".join(po))
    print(f"{len(texts)} texts, {len(own)} in opencpn-ios")
    for lang, m in missing.items():
        print(f"{lang}: {len(m)} without translation")
        if check:
            for en in m:
                print("  " + en.replace("\x04", " | "))
    if check and stale:
        print("not up to date (run python3 scripts/ios-po.py): " + ", ".join(stale))
    if check and (missing or stale):
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
