#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# This file is part of PiscaLab.
# Copyright (C) 2026 The PiscaLab contributors
#
# PiscaLab is free software: you can redistribute it and/or modify it
# under the terms of the GNU General Public License as published by the Free
# Software Foundation, either version 3 of the License, or (at your option)
# any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
# file for details.
"""Builds the PDF manuals from manual-<language>.md.

Needs python3-markdown, Chrome or Chromium (131 or newer) and pdftotext.
Usage: python3 docs/manual/gerar.py [pt en zh-TW]
"""
import html
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

import markdown

HERE = pathlib.Path(__file__).resolve().parent
LOGO = HERE.parents[1] / "data/marca/piscalab-nome-claro.svg"
CONTENTS = {"pt": "Conteúdo", "en": "Contents", "zh-TW": "目錄"}
SLOGAN = {"pt": "Simulador de circuitos eletrônicos e embarcados", "en": "Simulator for electronic and embedded circuits",
          "zh-TW": "電子與嵌入式電路模擬器"}
LANG = {"pt": "pt-BR", "en": "en", "zh-TW": "zh-TW"}
# Pictures of a window that needs less than the whole width of the page.
MEDIUM = {"novo-projeto", "biblioteca", "primeiro-circuito", "atmega328p-programa", "voltimetro-amperimetro",
          "multimetro", "contador-0-99", "gerador", "atmega328p-lcd", "joystick-servos"}


def browser():
    for name in ("google-chrome", "chromium", "chromium-browser"):
        if path := shutil.which(name):
            return path
    sys.exit("Chrome or Chromium not found.")


def print_pdf(page, pdf):
    with tempfile.TemporaryDirectory() as profile:
        subprocess.run([browser(), "--headless", "--no-sandbox", "--disable-gpu", f"--user-data-dir={profile}",
                        "--no-pdf-header-footer", "--generate-pdf-document-outline",
                        f"--print-to-pdf={pdf}", page.as_uri()],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def page_of_each(pdf, titles):
    """Page of each chapter: the headings come in order after the contents."""
    text = subprocess.run(["pdftotext", "-layout", pdf, "-"], check=True, capture_output=True, text=True).stdout
    squeeze = lambda s: re.sub(r"\s+", "", s)
    pages = [[squeeze(line) for line in p.splitlines()] for p in text.split("\f")]
    found, page = [], 2
    for title in titles:
        while page < len(pages) and squeeze(title) not in pages[page]:
            page += 1
        if page >= len(pages):
            sys.exit(f"Chapter not found in the PDF: {title}")
        found.append(page + 1)
    return found


def build(lang):
    source = (HERE / f"manual-{lang}.md").read_text(encoding="utf-8")
    title, version, source = re.match(r"# (.+?)\n+(.+?)\n+(.*)", source, re.S).groups()
    md = markdown.Markdown(extensions=["tables", "attr_list", "toc", "sane_lists"])
    body = md.convert(source)

    def figure(m):
        name = pathlib.Path(re.search(r'src="([^"]+)"', m[1])[1]).stem
        alt = re.search(r'alt="([^"]*)"', m[1])[1]
        return f'<figure class="{"medium" if name in MEDIUM else ""}">{m[1]}<figcaption>{alt}</figcaption></figure>'

    body = re.sub(r"<p>(<img [^>]+>)</p>", figure, body)
    chapters = [(m[1], html.unescape(m[2])) for m in re.finditer(r'<h2(?: class="page")? id="([^"]+)">(.+?)</h2>', body)]
    pages = [0] * len(chapters)
    pdf = HERE / f"PiscaLab-manual-{lang}.pdf"
    page = HERE / f".manual-{lang}.html"
    try:
        for _ in range(2):  # the second time with the page numbers
            contents = "".join(f'<li><a href="#{i}"><span>{html.escape(t)}</span><i></i>{n or "00"}</a></li>'
                               for (i, t), n in zip(chapters, pages))
            page.write_text(
                f'<!DOCTYPE html><html lang="{LANG[lang]}"><meta charset="utf-8"><title>PiscaLab · {title}</title>'
                f'<link rel="stylesheet" href="manual.css"><section class="cover"><img class="logo" src="{LOGO.as_uri()}">'
                f'<h1>{title}</h1><p>{SLOGAN[lang]}</p><p>{version}</p><img class="shot" src="imagens/{lang}/joystick-servos.png"></section>'
                f'<section class="toc"><h2>{CONTENTS[lang]}</h2><ol>{contents}</ol></section>{body}</html>',
                encoding="utf-8")
            print_pdf(page, pdf)
            pages = page_of_each(pdf, [t for _, t in chapters])
    finally:
        page.unlink(missing_ok=True)
    print(f"{pdf.name}: {pages[-1]} pages")


if __name__ == "__main__":
    for language in sys.argv[1:] or CONTENTS:
        build(language)
