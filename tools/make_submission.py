"""Build the submission folder for CS3005 Term Project 1.

Run from the repository root with python tools/make_submission.py.
Add --final after committing the report to reuse that exact PDF and package the revision.

It prints three PDFs with Microsoft Edge (or Chrome) in headless mode:
  * CS3005_Project1_Report.pdf                    (report/CS3005_Project1_Report.html)
  * CS3005_Project1_Test_Document.pdf             (docs/TEST_RESULTS.md, MEMORY_CHECK.md, MUTATION_TESTING.md)
  * CS3005_Project1_Contributions_and_AI_Use.pdf  (docs/CONTRIBUTIONS.md, docs/AI_USE_STATEMENT.md)
and copies them, the sources, data, tests, results, documentation and the commit
history (docs/COMMIT_HISTORY.txt) into
submission/CS3005_Project1_240201009_230201023/, ready to be zipped and uploaded.
Only files known to git (tracked or new, not ignored) are copied, so build outputs
never end up in the submission.
"""
import argparse
import html
import os
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
NAME = "CS3005_Project1_240201009_230201023"
OUT = ROOT / "submission" / NAME

INCLUDE_DIRS = ("src/", "tests/", "data/", "scripts/", "results/", "tools/", "docs/", ".github/")
INCLUDE_FILES = ("README.md", "build.bat", "Makefile")
EXCLUDE = {"docs/SUBMISSION_CHECKLIST.md", "docs/DEMO_VIDEO_SCRIPT.md"}

BROWSERS = [
    Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) / "Microsoft/Edge/Application/msedge.exe",
    Path(os.environ.get("ProgramFiles", r"C:\Program Files")) / "Microsoft/Edge/Application/msedge.exe",
    Path(os.environ.get("ProgramFiles", r"C:\Program Files")) / "Google/Chrome/Application/chrome.exe",
]

STYLE = """
  @page { size: A4 %(orient)s; margin: 18mm 16mm 18mm 16mm;
          @bottom-center { content: counter(page); font: 10pt "Times New Roman", serif; } }
  body { font-family: "Times New Roman", Times, serif; font-size: 11pt; line-height: 1.35; color: #000; margin: 0; }
  h1 { font-size: 16pt; text-align: center; margin: 0 0 4pt; }
  .sub { text-align: center; font-size: 11pt; margin-bottom: 14pt; }
  h2 { font-size: 13pt; margin: 16pt 0 6pt; break-after: avoid; }
  p { margin: 0 0 6pt; text-align: justify; }
  ul { margin: 0 0 6pt; padding-left: 20pt; } li { margin-bottom: 2pt; text-align: justify; }
  code { font-family: "Courier New", Courier, monospace; font-size: 0.88em; }
  table { border-collapse: collapse; width: 100%%; margin: 4pt 0 10pt; font-size: %(tsize)s; line-height: 1.25; }
  thead { display: table-header-group; } tr { break-inside: avoid; }
  th, td { border: 0.5pt solid #000; padding: 2pt 4pt; vertical-align: top; text-align: left; }
  th { background: #e6e6e6; font-weight: bold; }
  .pagebreak { break-before: page; }
"""


def inline(text):
    """Escape HTML, then turn `code`, **bold** and *italic* into tags."""
    text = html.escape(text, quote=False)
    text = re.sub(r"`([^`]+)`", r"<code>\1</code>", text)
    text = re.sub(r"\*\*([^*]+)\*\*", r"<b>\1</b>", text)
    text = re.sub(r"(?<![\w*])\*([^*\s][^*]*)\*(?![\w*])", r"<i>\1</i>", text)
    return text


def md_to_html(md, skip_title=False):
    """Small Markdown subset used by the docs: headings, paragraphs, lists, tables."""
    out, para, lines = [], [], md.splitlines()
    i = 0

    def flush():
        if para:
            out.append("<p>" + inline(" ".join(para)) + "</p>")
            para.clear()

    while i < len(lines):
        line = lines[i]
        s = line.strip()
        if not s:
            flush()
            i += 1
        elif s.startswith("#"):
            flush()
            level = len(s) - len(s.lstrip("#"))
            if not (skip_title and level == 1):
                tag = "h2" if level <= 2 else "h3"
                out.append("<%s>%s</%s>" % (tag, inline(s.lstrip("#").strip()), tag))
            i += 1
        elif s.startswith("|"):
            flush()
            rows = []
            while i < len(lines) and lines[i].strip().startswith("|"):
                cells = [c.strip() for c in lines[i].strip().strip("|").split("|")]
                if not all(re.fullmatch(r":?-{2,}:?", c) for c in cells):
                    rows.append(cells)
                i += 1
            out.append("<table><thead><tr>" + "".join("<th>%s</th>" % inline(c) for c in rows[0]) +
                       "</tr></thead><tbody>")
            for r in rows[1:]:
                out.append("<tr>" + "".join("<td>%s</td>" % inline(c) for c in r) + "</tr>")
            out.append("</tbody></table>")
        elif re.match(r"^\s*[*-] ", line):
            flush()
            out.append("<ul>")
            depth = 0
            while i < len(lines) and lines[i].strip():
                m = re.match(r"^(\s*)[*-] (.*)$", lines[i])
                if m:
                    d = 1 if len(m.group(1)) >= 2 else 0
                    while depth < d:
                        out.append("<ul>")
                        depth += 1
                    while depth > d:
                        out.append("</ul>")
                        depth -= 1
                    out.append("<li>" + inline(m.group(2)))
                else:                       # continuation line of the last item
                    out[-1] += " " + inline(lines[i].strip())
                i += 1
            while depth > 0:
                out.append("</ul>")
                depth -= 1
            out.append("</ul>")
        else:
            para.append(s)
            i += 1
    flush()
    return "\n".join(out)


def page(title, body, landscape=False, tsize="9pt"):
    style = STYLE % {"orient": "landscape" if landscape else "portrait", "tsize": tsize}
    return ("<!DOCTYPE html>\n<html lang=\"en\"><head><meta charset=\"utf-8\"><title>%s</title>"
            "<style>%s</style></head><body>\n%s\n</body></html>\n") % (html.escape(title), style, body)


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


def find_browser():
    for b in BROWSERS:
        if b.is_file():
            return b
    sys.exit("Microsoft Edge or Google Chrome was not found; it is needed to print the PDFs.")


def print_pdf(browser, html_file, pdf_file):
    (ROOT / "build").mkdir(exist_ok=True)
    profile = tempfile.mkdtemp(prefix="imgproc_pdf_", dir=ROOT / "build")
    try:
        if pdf_file.exists():
            pdf_file.unlink()
        subprocess.run([str(browser), "--headless", "--no-first-run", "--disable-extensions",
                        "--disable-background-networking", "--disable-sync", "--disable-gpu",
                        "--no-pdf-header-footer", "--user-data-dir=" + profile,
                        "--print-to-pdf=" + str(pdf_file), html_file.resolve().as_uri()],
                       check=True, timeout=90)
    finally:
        shutil.rmtree(profile, ignore_errors=True)
    if not pdf_file.is_file() or pdf_file.stat().st_size == 0:
        sys.exit("printing %s failed" % html_file)
    print("  %-45s %7d KB" % (pdf_file.name, pdf_file.stat().st_size // 1024))


def project_files(tracked_only=False):
    """Files git knows about (tracked or new and not ignored) that belong in the submission."""
    extra = [] if tracked_only else ["--others", "--exclude-standard"]
    res = subprocess.run(["git", "ls-files", "--cached", *extra, "-z"],
                         cwd=ROOT, check=True, capture_output=True)
    for name in sorted(n for n in res.stdout.decode("utf-8").split("\0") if n):
        if name in EXCLUDE or not (ROOT / name).is_file():
            continue
        if name in INCLUDE_FILES or name.startswith(INCLUDE_DIRS):
            yield name


def write_commit_history(path, snapshot=False):
    """Version-control evidence: every commit with date, author, subject and changed files."""
    log = subprocess.run(["git", "log", "--reverse", "--date=format:%Y-%m-%d %H:%M", "--stat=100",
                          "--format=commit %h   %ad   %an%n    %s%n"],
                         cwd=ROOT, check=True, capture_output=True).stdout.decode("utf-8")
    count = subprocess.run(["git", "rev-list", "--count", "HEAD"], cwd=ROOT, check=True,
                           capture_output=True).stdout.decode().strip()
    rev = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    header = ("Commit history of https://github.com/orhanakt/iipaac (oldest first)\n"
              f"Submission revision: {rev}\n"
              "CS3005 Term Project 1 - Orhan Akturk (240201009), Havana Sinem Mulayim (230201023)\n"
              "%s commits. Generated with: git log --reverse --stat\n\n" % count)
    if snapshot:
        header = header.replace("Submission revision:", "Base revision:")
        header += "This working copy includes subsequent local changes described in docs/CONTRIBUTIONS.md.\n\n"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(header + log, encoding="utf-8", newline="\r\n")


def main(final=False, snapshot=False):
    out = OUT.with_name(NAME + "_Final") if final else OUT
    if snapshot:
        out = OUT.with_name(NAME + "_Updated")
        if out.exists() or out.with_suffix(".zip").exists():
            sys.exit("The updated package already exists. Use a fresh output name to preserve it.")
    if final:
        dirty = subprocess.check_output(["git", "status", "--porcelain", "--", *INCLUDE_FILES,
                                         *INCLUDE_DIRS, "report/"], cwd=ROOT, text=True, encoding="utf-8")
        if dirty:
            sys.exit("Commit project changes before packaging the final revision.\n" + dirty)
        if out.exists() or out.with_suffix(".zip").exists():
            sys.exit("The final package already exists. Move it first to preserve the old copy.")
    browser = find_browser()
    group = "Orhan Akt&uuml;rk (240201009) &middot; Havana Sinem M&uuml;layim (230201023)"
    (ROOT / "build").mkdir(exist_ok=True)
    tmp = Path(tempfile.mkdtemp(prefix="imgproc_sub_", dir=ROOT / "build"))
    try:
        test_html = tmp / "test_document.html"
        test_html.write_text(page(
            "CS3005 Project 1 - Test Document",
            "<h1>Test Document</h1><div class=\"sub\">CS3005 Term Project 1 &mdash; Interactive Image Processing and "
            "Analysis Application in C<br>%s</div>\n" % group +
            "<h2>1. Correctness tests</h2>\n" + md_to_html(read("docs/TEST_RESULTS.md"), skip_title=True) +
            "\n<div class=\"pagebreak\"></div><h2>2. Memory check</h2>\n" +
            md_to_html(read("docs/MEMORY_CHECK.md"), skip_title=True) +
            "\n<h2>3. Mutation testing</h2>\n" + md_to_html(read("docs/MUTATION_TESTING.md"), skip_title=True),
            landscape=True, tsize="8.6pt"), encoding="utf-8")

        contrib_html = tmp / "contributions_ai_use.html"
        contrib_html.write_text(page(
            "CS3005 Project 1 - Contribution Table and AI-Use Statement",
            "<h1>Contribution Table and AI-Use Statement</h1><div class=\"sub\">CS3005 Term Project 1 &mdash; "
            "Interactive Image Processing and Analysis Application in C<br>%s</div>\n" % group +
            "<h2>1. Contribution table</h2>\n" + md_to_html(re.sub(r"^CS3005 Term Project 1 .*$", "", read("docs/CONTRIBUTIONS.md"), flags=re.M),
                                  skip_title=True) +
            "\n<h2>2. AI-use statement</h2>\n" +
            md_to_html(re.sub(r"^CS3005 Term Project 1 .*$", "", read("docs/AI_USE_STATEMENT.md"), flags=re.M),
                       skip_title=True)), encoding="utf-8")

        if not final and not snapshot and out.exists():
            shutil.rmtree(out)
        out.mkdir(parents=True)
        print("Printing PDFs:")
        report_pdf = ROOT / "report" / "CS3005_Project1_Report.pdf"
        if not final:
            draft = tmp / report_pdf.name
            print_pdf(browser, ROOT / "report" / "CS3005_Project1_Report.html", draft)
            shutil.copy2(draft, report_pdf)
        shutil.copy2(report_pdf, out / report_pdf.name)
        print_pdf(browser, test_html, out / "CS3005_Project1_Test_Document.pdf")
        print_pdf(browser, contrib_html, out / "CS3005_Project1_Contributions_and_AI_Use.pdf")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    count = 0
    for name in project_files(tracked_only=final):
        dst = out / name
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(ROOT / name, dst)
        count += 1
    write_commit_history(out / "docs" / "COMMIT_HISTORY.txt", snapshot)
    print("Copied %d project files and wrote docs/COMMIT_HISTORY.txt." % count)
    print("Submission folder: %s" % out)
    if final or snapshot:
        archive = out.with_suffix(".zip")
        with zipfile.ZipFile(archive, "x", compression=zipfile.ZIP_DEFLATED) as z:
            for file in sorted(out.rglob("*")):
                if file.is_file():
                    z.write(file, NAME + "/" + file.relative_to(out).as_posix())
        with zipfile.ZipFile(archive) as z:
            if z.testzip() is not None:
                sys.exit("Archive verification failed.")
        print("Verified archive: %s" % archive)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--snapshot", action="store_true", help="Package the working copy in a new Updated ZIP.")
    mode.add_argument("--final", action="store_true", help="Package a clean revision with its committed report.")
    args = parser.parse_args()
    main(final=args.final, snapshot=args.snapshot)
