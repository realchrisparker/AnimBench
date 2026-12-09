# Builds the PDF of the AnimBench user manual from Documentation/AnimBench_User_Manual.md. Not packaged with the plugin.
#
#   python Docs/build_manual_pdf.py [output.pdf ...]
#
# By default it writes Documentation/AnimBench_User_Manual.pdf, which is packaged with the plugin (it is not kept in git). Give one or
# more paths to write it there instead. Images the manual shows (Documentation/Images) are put into the PDF. Needs Python with the
# "markdown", "pypdf" and "reportlab" packages, and Microsoft Edge (or Chrome) to print the page. The Markdown file stays the
# source of truth: rebuild the PDF after changing it.
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import base64
import html
import io
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

import markdown
from pypdf import PdfReader, PdfWriter
from reportlab.lib.pagesizes import A4
from reportlab.pdfgen import canvas

PLUGIN = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCE = os.path.join(PLUGIN, "Documentation", "AnimBench_User_Manual.md")
# The PDF ships with the plugin (Documentation/ is packaged, see Config/FilterPlugin.ini).
OUTPUTS = sys.argv[1:] or [os.path.join(PLUGIN, "Documentation", "AnimBench_User_Manual.pdf")]
BROWSERS = [r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe", r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",
            r"C:\Program Files\Google\Chrome\Application\chrome.exe"]

CSS = """
@page { size: A4; margin: 18mm 17mm 20mm 17mm; }
* { box-sizing: border-box; }
body { font-family: "Segoe UI", Arial, sans-serif; font-size: 9.6pt; line-height: 1.5; color: #1d1d1f; margin: 0; }
a { color: #b4561a; text-decoration: none; }
h1, h2, h3 { color: #111; line-height: 1.25; break-after: avoid; }
h2 { font-size: 19pt; margin: 26pt 0 10pt; padding-bottom: 6pt; border-bottom: 2.5pt solid #eb8c29; }
h3 { font-size: 12.5pt; margin: 16pt 0 6pt; }
p, li { orphans: 3; widows: 3; }
ul, ol { padding-left: 18pt; }
li { margin: 2pt 0; }
code { font-family: Consolas, "Cascadia Mono", monospace; font-size: 8.6pt; background: #f3f1ee; padding: 0.5pt 3pt; border-radius: 2pt; }
pre { background: #f6f4f1; border: 0.75pt solid #e2ddd6; border-radius: 4pt; padding: 7pt 9pt; white-space: pre-wrap; word-break: break-word; break-inside: avoid; }
pre code { background: none; padding: 0; font-size: 8.2pt; line-height: 1.4; }
table { border-collapse: collapse; width: 100%; margin: 8pt 0 10pt; font-size: 8.4pt; }
th, td { border: 0.75pt solid #ddd6cc; padding: 4pt 6pt; vertical-align: top; text-align: left; }
th { background: #f3ede5; }
tr { break-inside: avoid; }
td code, th code { word-break: break-word; }
hr { display: none; }
p > img { display: block; width: 100%; border: 0.75pt solid #d8d2ca; border-radius: 3pt; margin: 4pt 0 0; break-inside: avoid; }
p:has(> img) + p > em:only-child { display: block; font-size: 8.4pt; color: #666; margin-top: -4pt; }
.cover { height: 250mm; display: flex; flex-direction: column; justify-content: center; }
.cover .mark { width: 54pt; height: 6pt; background: #eb8c29; border-radius: 3pt; margin-bottom: 18pt; }
.cover h1 { font-size: 34pt; margin: 0 0 8pt; }
.cover .sub { font-size: 12.5pt; color: #555; }
.cover .intro { font-size: 10.5pt; margin-top: 26pt; max-width: 135mm; }
.cover .by { margin-top: 60pt; font-size: 9.5pt; color: #777; }
.contents h2 { margin-top: 0; }
.contents { break-after: page; }
.contents ol { font-size: 10.5pt; line-height: 1.9; }
.end { margin-top: 24pt; font-size: 8.5pt; color: #777; }
"""


def nest_lists(text):
    """The manual indents nested list items by 2 spaces (as GitHub reads them); Python-Markdown needs 4. Code blocks are left alone."""
    out, in_code = [], False
    for line in text.split("\n"):
        if line.lstrip().startswith("```"):
            in_code = not in_code
        elif not in_code:
            match = re.match(r"^( +)(- |\d+\. )", line)
            if match:
                line = " " * (len(match.group(1)) * 2) + line[len(match.group(1)):]
        out.append(line)
    return "\n".join(out)


def build_html():
    with open(SOURCE, encoding="utf-8") as f:
        text = nest_lists(f.read())

    # The Markdown starts with the title, the version line and an introduction, then a Contents list, then the chapters.
    title = re.search(r"^# (.+)$", text, re.M).group(1).strip()
    head, rest = text.split("## Contents", 1)
    version = head.splitlines()[2].strip() if len(head.splitlines()) > 2 else ""
    intro = "\n".join(head.splitlines()[3:]).strip()
    contents, chapters = rest.split("\n## ", 1)
    chapters = "## " + chapters
    # The copyright line after the last rule goes to the end of the document.
    footer = ""
    if "\n---\n" in chapters:
        chapters, footer = chapters.rsplit("\n---\n", 1)

    def md(source):
        out = markdown.markdown(source, extensions=["tables", "fenced_code", "toc", "sane_lists"])
        # Images next to the manual (Images/AnimBench_Tab.jpg) are put into the page, so the HTML can be printed from anywhere.
        def embed(match):
            path = os.path.join(os.path.dirname(SOURCE), match.group(2).replace("/", os.sep))
            if not os.path.exists(path):
                return match.group(0)
            kind = "jpeg" if path.lower().endswith((".jpg", ".jpeg")) else "png"
            with open(path, "rb") as f:
                return '%sdata:image/%s;base64,%s"' % (match.group(1), kind, base64.b64encode(f.read()).decode("ascii"))
        return re.sub(r'(<img[^>]*?src=")(?!data:|https?:)([^"]+)"', embed, out)
    return """<!doctype html><html lang="en"><head><meta charset="utf-8"><title>{title}</title><style>{css}</style></head><body>
<section class="cover"><div class="mark"></div><h1>{title}</h1><div class="sub">{version}</div><div class="intro">{intro}</div>
<div class="by">Job Studios</div></section>
<section class="contents"><h2>Contents</h2>{contents}</section>
{chapters}
<div class="end">{footer}</div>
</body></html>""".format(title=html.escape(title), css=CSS, version=html.escape(version), intro=md(intro), contents=md(contents),
                         chapters=md(chapters), footer=md(footer.strip()))


def print_pdf(html_path, pdf_path):
    browser = next((b for b in BROWSERS if os.path.exists(b)), None)
    if not browser:
        raise RuntimeError("Microsoft Edge or Google Chrome is needed to print the PDF.")
    profile = tempfile.mkdtemp(prefix="abmanual_")
    try:
        subprocess.run([browser, "--headless=new", "--disable-gpu", "--no-first-run", "--user-data-dir=" + profile, "--no-pdf-header-footer",
                        "--print-to-pdf-no-header", "--print-to-pdf=" + pdf_path, "file:///" + html_path.replace("\\", "/")],
                       check=True, timeout=180, capture_output=True)
        # Edge's launcher can return before the browser it started has printed: wait until the PDF is there and stops growing.
        deadline, size = time.time() + 180, -1
        while time.time() < deadline:
            if os.path.exists(pdf_path) and os.path.getsize(pdf_path) == size and size > 0:
                break
            size = os.path.getsize(pdf_path) if os.path.exists(pdf_path) else -1
            time.sleep(1.0)
    finally:
        shutil.rmtree(profile, ignore_errors=True)
    if not os.path.exists(pdf_path):
        raise RuntimeError("The browser did not write the PDF.")


def number_pages(pdf_path, title):
    """Adds "AnimBench User Manual · page n of N" at the foot of every page but the cover."""
    writer = PdfWriter(clone_from=pdf_path)
    total = len(writer.pages)
    for index, page in enumerate(writer.pages):
        if index > 0:
            width, height = float(page.mediabox.width), float(page.mediabox.height)
            stamp = io.BytesIO()
            c = canvas.Canvas(stamp, pagesize=(width, height))
            c.setFont("Helvetica", 7.5)
            c.setFillGray(0.45)
            c.drawString(48, 30, title)
            c.drawRightString(width - 48, 30, "%d / %d" % (index + 1, total))
            c.save()
            stamp.seek(0)
            page.merge_page(PdfReader(stamp).pages[0])
    writer.add_metadata({"/Title": title, "/Author": "Job Studios", "/Subject": "AnimBench user manual"})
    with open(pdf_path, "wb") as f:
        writer.write(f)
    return total


def main():
    work = tempfile.mkdtemp(prefix="abmanual_build_")
    try:
        html_path = os.path.join(work, "AnimBench_User_Manual.html")
        with open(html_path, "w", encoding="utf-8") as f:
            f.write(build_html())
        pdf_path = os.path.join(work, "manual.pdf")
        print_pdf(html_path, pdf_path)
        pages = number_pages(pdf_path, "AnimBench User Manual")
        for output in OUTPUTS:
            if os.path.isdir(os.path.dirname(os.path.abspath(output))):
                shutil.copyfile(pdf_path, output)
                print("Wrote %s (%d pages)" % (output, pages))
    finally:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    main()
