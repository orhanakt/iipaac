#!/usr/bin/env python3
"""
mutation_test.py - Measures how good the test suite is at finding bugs.

Each "mutant" below is one small, realistic bug (an off-by-one, a wrong
comparison, a forgotten line). For every mutant the script uses a temporary project copy,
inserts that single bug, rebuilds
test_runner, runs it, and records which tests fail. A mutant that makes no
test fail shows a gap in the tests.

Usage (from the project root, Windows with Visual Studio Build Tools):
    python tools/mutation_test.py               # writes docs/MUTATION_TESTING.md

Both imgproc.exe and test_runner.exe are rebuilt for each variant, so the
end-to-end menu tests take part as well. For mutants in src/gui.c the
graphical interface is also driven by tools/gui_check.ps1, because the window
code can only be tested by running the window.
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

PROJECT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# (id, file, description, original text, buggy text)
MUTANTS = [
    ("M01", "src/intensity.c", "threshold uses > instead of >=",
     "dst->pixels[i] = (unsigned char)(src->pixels[i] >= t ? src->maxval : 0);",
     "dst->pixels[i] = (unsigned char)(src->pixels[i] > t ? src->maxval : 0);"),
    ("M02", "src/transform.c", "crop rejects a rectangle that ends exactly at the border",
     "(long)x + w > src->width", "(long)x + w >= src->width"),
    ("M03", "src/transform.c", "rotate 90 transposes instead of rotating",
     "IMG_AT(dst, h - 1 - y, x) = v;", "IMG_AT(dst, y, x) = v;"),
    ("M04", "src/filter.c", "mean filter truncates instead of rounding",
     "dst->pixels[i] = (unsigned char)((sums[i] + area / 2) / area); /* rounded */",
     "dst->pixels[i] = (unsigned char)(sums[i] / area);"),
    ("M05", "src/edge.c", "hysteresis keeps only weak pixels that directly touch a strong pixel",
     "                if (cls[q] == 1 && !edges[q]) {\n                    edges[q] = 1;\n                    stack[top++] = q;",
     "                if (cls[q] == 1 && !edges[q] && cls[p] == 2) {\n                    edges[q] = 1;"),
    ("M06", "src/lbp.c", "LBP compares neighbour > centre instead of >=",
     "if (v >= center) {", "if (v > center) {"),
    ("M07", "src/session.c", "a new operation does not clear the redo stack",
     "    s->current = result;\n    stack_clear(s->redo, &s->redo_count);", "    s->current = result;"),
    ("M08", "src/image_io.c", "loader accepts pixel values above maxval",
     "            if (too_big) {\n                set_error(err, errlen, \"pixel value %s at row",
     "            if (0) {\n                set_error(err, errlen, \"pixel value %s at row"),
    ("M09", "src/noise.c", "salt-and-pepper noise produces only salt",
     "(i < count / 2 ? 0 : clean->maxval)", "(clean->maxval)"),
    ("M10", "src/session.c", "undo does not restore the history pipeline",
     "    s->history.pipeline = e->pipeline;", "    sl_free(&e->pipeline);"),
    ("M11", "src/filter.c", "median picks the element after the middle",
     "IMG_AT(dst, x, y) = window[area / 2];", "IMG_AT(dst, x, y) = window[area / 2 + 1];"),
    ("M12", "src/filter.c", "Gaussian kernel is not normalised",
     "        g[i] /= sum;   /* normalise: weights sum to 1 */", "        (void)sum;"),
    ("M13", "src/transform.c", "reduction divides by the wrong block area",
     "            IMG_AT(dst, x, y) = (unsigned char)((sum + area / 2) / area);",
     "            IMG_AT(dst, x, y) = (unsigned char)((sum + area / 2) / (area + 1));"),
    ("M14", "src/intensity.c", "equalization divides by N instead of N - cdf_min",
     "        lut[v] = clamp_round(num * src->maxval / (double)((unsigned long)n - cdf_min), src->maxval);",
     "        lut[v] = clamp_round(num * src->maxval / (double)((unsigned long)n), src->maxval);"),
    ("M15", "src/edge.c", "Sobel uses Prewitt weights (side weight 1)",
     "double c = (kernel == EDGE_SOBEL) ? 2.0 : 1.0;", "double c = 1.0;"),
    ("M16", "src/transform.c", "horizontal flip writes the row upside down",
     "IMG_AT(dst, src->width - 1 - x, y) = IMG_AT(src, x, y);",
     "IMG_AT(dst, src->width - 1 - x, src->height - 1 - y) = IMG_AT(src, x, y);"),
    ("M17", "src/intensity.c", "negative uses 255 instead of the image's maxval",
     "dst->pixels[i] = (unsigned char)(src->maxval - src->pixels[i]);",
     "dst->pixels[i] = (unsigned char)clamp_int(255 - src->pixels[i], 0, src->maxval);"),
    ("M18", "src/intensity.c", "contrast stretch has no guard for a constant image (division by zero)",
     "    if (hi <= lo) {\n        /* constant (or nearly constant) image",
     "    if (0) {\n        /* constant (or nearly constant) image"),
    ("M19", "src/session.c", "reset is not recorded on the undo stack (cannot be undone)",
     '    commit(s, copy, &empty, "reset");', '    image_free(s->current); s->current = copy;'),
    ("M20", "src/image_io.c", "P2 writer leaves out the last pixel",
     "        for (i = 0; ok && i < count; i++) {\n            char num[8];",
     "        for (i = 0; ok && i + 1 < count; i++) {\n            char num[8];"),
    ("M21", "src/ui.c", "command-prompt load replaces unsaved work without asking",
     "        if (script_line_is_load(line) && !confirm_discard(s)) {",
     "        if (0) {"),
    ("M22", "src/intensity.c", "adaptive threshold uses >= (a tie becomes foreground)",
     "(double)src->pixels[i] > mean[i] - c ? src->maxval : 0", "(double)src->pixels[i] >= mean[i] - c ? src->maxval : 0"),
    ("M23", "src/transform.c", "bilinear resize without pixel-centre alignment",
     "            double fx = (x + 0.5) * sx - 0.5;", "            double fx = x * sx;"),
    ("M24", "src/main.c", "--batch reports success even when a file failed",
     "        return done == argc - 4 ? 0 : 1;", "        return 0;"),
    ("M25", "src/ops.c", "expected size of a reduction rounds up instead of down",
     "        *w = src->width / as_int(p[0]);", "        *w = (src->width + as_int(p[0]) - 1) / as_int(p[0]);"),
    ("M26", "src/util.c", "output folders: missing parent folders are not created",
     "        if ((buf[i] == '/' || buf[i] == '\\\\') && buf[i - 1] != '/'",
     "        if (0 && (buf[i] == '/' || buf[i] == '\\\\') && buf[i - 1] != '/'"),
    ("M27", "src/image_io.c", "P2 loader ignores values after the last pixel",
     "        if (read_token(f, tok, sizeof tok, NULL) != 0) {", "        if (0) {"),
    ("M28", "src/ui.c", "menu overwrites an existing file without asking",
     "    if (!util_file_exists(path)) {\n        return 1;", "    if (1) {\n        return 1;"),
    ("M29", "src/stats.c", "verdict 'supported' although the interval contains zero",
     "    if (expect > 0 ? lo > 0.0 : hi < 0.0) {", "    if (expect > 0 ? hi > 0.0 : hi < 0.0) {"),
    ("M30", "src/intensity.c", "gamma correction uses 1/gamma",
     "pow(x, gamma) * src->maxval", "pow(x, 1.0 / gamma) * src->maxval"),
    ("M31", "src/stats.c", "standard deviation divides by n instead of n - 1",
     "    s.sd = s.n > 1 ? sqrt(sq / (s.n - 1)) : 0.0;", "    s.sd = s.n > 1 ? sqrt(sq / s.n) : 0.0;"),
    ("M32", "src/ui.c", "statistics are not shown after loading",
     "        print_stats_block(\"Dimensions and basic statistics:\", s->current);", ""),
    ("M33", "src/history.c", "history export writes commands instead of readable descriptions",
     "        history_describe_step(h->pipeline.items[i], step, sizeof step);\n        fprintf(f, \" -> %s\", step);",
     "        (void)step;\n        fprintf(f, \" -> %s\", h->pipeline.items[i]);"),
    ("M34", "src/transform.c", "'reduce D reject' checks only the width",
     "    if (policy == REDUCE_REJECT && (src->width % divisor != 0 || src->height % divisor != 0)) {",
     "    if (policy == REDUCE_REJECT && src->width % divisor != 0) {"),
    ("M35", "src/ops.c", "the word 'reject' is read as the default policy (discard)",
     "                op->p[i] = REDUCE_REJECT;", "                op->p[i] = REDUCE_DISCARD;"),
    ("M36", "src/gui.c", "GUI form: an empty box before a filled one is not reported",
     "        if (vals[i][0] == '\\0') {\n            char labels", "        if (0) {\n            char labels"),
    ("M37", "src/gui.c", "GUI: closing the window drops unsaved changes without asking",
     "        if (g == NULL || gui_confirm_discard(g)) {", "        if (1) {"),
    ("M38", "src/gui.c", "GUI: the Undo button calls redo",
     "        if (session_undo(&g->s, label, sizeof label, err, sizeof err)) {",
     "        if (session_redo(&g->s, label, sizeof label, err, sizeof err)) {"),
    ("M39", "src/gui.c", "GUI: Save replaces an existing file without asking",
     "    if (!util_file_exists(path)) {", "    if (1) {"),
]
# Note: "PSNR returns 10*log10(MAX^2/0)" instead of the explicit infinity is
# NOT a useful mutant: in IEEE arithmetic it also yields +infinity, so no test
# can tell the two programs apart (an "equivalent mutant").

MODULES = [
    "util", "image", "image_io", "transform", "intensity", "filter", "edge", "lbp", "noise",
    "metrics", "history", "ops", "session", "script", "samples", "experiment", "viewer", "input",
    "ui", "stats", "memcheck", "gui", "lab", "lab_window",
]


def find_vcvars():
    vswhere = os.path.join(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"),
                           "Microsoft Visual Studio", "Installer", "vswhere.exe")
    if not os.path.exists(vswhere):
        sys.exit("error: vswhere.exe not found - Visual Studio Build Tools are required")
    path = subprocess.run([vswhere, "-latest", "-products", "*", "-requires",
                           "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property",
                           "installationPath"], capture_output=True, text=True).stdout.strip()
    vcvars = os.path.join(path, "VC", "Auxiliary", "Build", "vcvars64.bat")
    if not os.path.exists(vcvars):
        sys.exit("error: vcvars64.bat not found")
    return vcvars


def copy_project(work):
    for d in ("src", "tests", "data", "scripts"):
        shutil.copytree(os.path.join(PROJECT, d), os.path.join(work, d),
                        ignore=shutil.ignore_patterns("out"))


def build_and_test(work, vcvars, changed=None):
    # Every mutant changes exactly one translation unit. Keep the baseline
    # objects immutable and link just that one replacement into both programs.
    flags = "/nologo /std:c11 /O2 /D_CRT_SECURE_NO_WARNINGS /Isrc"
    if changed is None:
        sources = " ".join(f"src\\{m}.c" for m in MODULES)
        compile_cmd = f'mkdir base && cl {flags} /MP4 /c {sources} src\\main.c tests\\test_main.c /Fobase\\'
    else:
        compile_cmd = f'cl {flags} /c src\\{changed}.c /Fomutant.obj'

    def obj(name):
        return 'mutant.obj' if name == changed else f'base\\{name}.obj'

    shared = " ".join(obj(m) for m in MODULES)
    libs = "user32.lib gdi32.lib comdlg32.lib comctl32.lib /link /MANIFEST:EMBED"
    cmd = (f'call "{vcvars}" >nul 2>nul && cd /d "{work}" && {compile_cmd} >build.log 2>&1 && '
           f'cl /nologo {shared} {obj("main")} /Fe:imgproc.exe {libs} >>build.log 2>&1 && '
           f'cl /nologo {shared} {obj("test_main")} /Fe:test_runner.exe {libs} >>build.log 2>&1 && '
           f'.\\test_runner.exe --imgproc .\\imgproc.exe > run.log 2>&1')
    # Keep every trial isolated. Old output directories would hide mkdir failures.
    out_dir = os.path.realpath(os.path.join(work, "tests", "out"))
    root = os.path.realpath(work)
    if os.path.commonpath([root, out_dir]) != root or out_dir == root:
        raise ValueError("test output escaped the temporary build")
    if os.path.isdir(out_dir):
        shutil.rmtree(out_dir)
    old_log = os.path.join(work, "run.log")
    if os.path.isfile(old_log):
        os.unlink(old_log)
    subprocess.run(cmd, shell=True, cwd=work)
    log = os.path.join(work, "run.log")
    if not os.path.exists(log) or os.path.getsize(log) == 0:
        return None
    text = open(log, encoding="utf-8", errors="replace").read()
    total = re.search(r"of (\d+) tests passed", text)
    fails = re.findall(r"\[FAIL\] (T\d+)", text)
    if total is None:
        fails.append("test runner crashed")   # a crash also reveals the bug
    return {"failed": fails, "total": int(total.group(1)) if total else 0}


def gui_check(work):
    """Drive the mutated program's GUI with tools/gui_check.ps1; True if it passes."""
    script = os.path.join(PROJECT, "tools", "gui_check.ps1")
    try:
        r = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", script,
                            "-Exe", os.path.join(work, "imgproc.exe"), "-WorkDir", work, "-Screenshot", os.path.join(work, "capture.png")],
                           capture_output=True, text=True, timeout=300)
    except subprocess.TimeoutExpired:
        return False
    if r.returncode != 0:
        print(r.stdout[-300:], r.stderr[-300:])
    return r.returncode == 0


def main():
    vcvars = find_vcvars()
    work = tempfile.mkdtemp(prefix="imgproc_mutation_")
    results = []
    copy_project(work)
    base = build_and_test(work, vcvars)
    if base is None or base["failed"]:
        sys.exit(f"error: the unmodified project does not pass its tests: {base}")
    if not gui_check(work):
        sys.exit("error: the unmodified project does not pass tools/gui_check.ps1")
    print(f"baseline: all {base['total']} tests and the GUI check pass")
    for mid, path, desc, old, new in MUTANTS:
        p = os.path.join(work, path)
        text = open(p, encoding="utf-8").read()
        if text.count(old) != 1:
            print(f"{mid}: pattern not found in {path} - update the mutant")
            results.append((mid, path, desc, None))
            continue
        open(p, "w", encoding="utf-8", newline="\n").write(text.replace(old, new))
        try:
            r = build_and_test(work, vcvars, os.path.splitext(os.path.basename(path))[0])
        finally:
            shutil.copy2(os.path.join(PROJECT, path), p)
        fails = None if r is None else r["failed"]
        if fails is not None and path == "src/gui.c" and not gui_check(work):
            fails.append("GUI check")
        print(f"{mid}: {desc}: {'BUILD FAILED' if fails is None else (', '.join(fails) or 'NOT CAUGHT')}")
        results.append((mid, path, desc, fails))
    shutil.rmtree(work, ignore_errors=True)

    caught = sum(1 for r in results if r[3])
    out = os.path.join(PROJECT, "docs", "MUTATION_TESTING.md")
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write("# Mutation testing\n\n")
        f.write("Generated by `python tools/mutation_test.py`. Each mutant is one deliberate, realistic "
                "bug inserted into a copy of the code; the test suite is then built and run. A mutant is "
                "*caught* when at least one test fails (all tests, including the end-to-end menu tests). "
                "Mutants in `src/gui.c` are also run through `tools/gui_check.ps1`, which drives the "
                "graphical interface; *GUI check* in the last column means that check failed.\n\n")
        f.write(f"**{caught} of {len(results)} mutants caught.**\n\n")
        f.write("| Mutant | File | Bug | Failing tests |\n|---|---|---|---|\n")
        for mid, path, desc, fails in results:
            cell = "build failed" if fails is None else (", ".join(fails) if fails else "**not caught**")
            f.write(f"| {mid} | `{path}` | {desc} | {cell} |\n")
    print(f"\n{caught} of {len(results)} mutants caught - written to {out}")
    return 0 if caught == len(results) else 1


if __name__ == "__main__":
    sys.exit(main())
