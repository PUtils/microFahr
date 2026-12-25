#!/usr/bin/env python3
"""mfc --target web, in a browser, in each of --web's modes: worker and jspi, which run nanoFahr's proved runner, and c, the tested C VM.
Each program is built natively and as a web page, and the page is served on localhost and loaded by headless Chrome, through
tests/browse.mjs. A worker page is served with the headers that make it cross-origin isolated, and once without them, where coi.js has to
add them. Life's page must print what the native program prints and end with its exit status; so must the others
here: an exit status above 255 and text that is not ASCII, and a loop long enough to run in many slices. A trap and a refused
file cannot be had from a program mfc accepts; nanoFahr's web/test/run.sh tests those on the module itself. Fire's page must open its canvas and show frames, and its first FRAMES frames must be the native program's, byte for byte, by hash:
the native side is the window runner built with host/mfrecord.c, which writes each frame's hash and needs no display. Leaving fire's page
must give it its quit, and it must end before the page is gone, in c and worker; in jspi the page cannot wait for that, as proved.html
says. A missing Chrome or node is a failure, not a skip.

usage: web.py mfc mfrun_record       CHROME names the browser, by default Google Chrome's usual place on macOS
"""
import html
import http.server
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading

FRAMES = 40
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CHROME = os.environ.get("CHROME", "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")

PROGRAMS = {
    "status": 'host void print(read u8[] text) = 1;\n'
              'i64 main() { u8[6] t = 0; t[0] = \'h\'; t[1] = \'i\'; t[2] = \' \'; t[3] = 195; t[4] = 169; t[5] = \'\\n\'; print(t); ret 300; }\n',
    "long": 'host void print(read u8[] text) = 1;\n'
            'i64 main() { u8[3] t = 0; t[0] = \'g\'; t[1] = \'o\'; t[2] = \'\\n\'; print(t); i64 s = 0;\n'
            '  for (i64 i = 0; i < 3000000; i++) { s = (s * 31 + i) % 1000003; }\n  print(t); ret s % 256; }\n',
}


def browse(directory, budget_ms, query="", isolated=True):
    """Serves directory on localhost, with the cross-origin isolation headers if isolated, and returns the DOM headless Chrome has once
    the page has set data-done, or after budget_ms."""
    class Handler(http.server.SimpleHTTPRequestHandler):
        def __init__(self, *a):
            super().__init__(*a, directory=directory)

        def end_headers(self):
            if isolated:
                self.send_header("Cross-Origin-Opener-Policy", "same-origin")
                self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
            super().end_headers()

        def log_message(self, *a):
            pass

    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        done = subprocess.run(["node", os.path.join(ROOT, "tests", "browse.mjs"), CHROME, f"http://127.0.0.1:{server.server_port}/{query}",
                               str(budget_ms)], capture_output=True, text=True, timeout=180)
    finally:
        server.shutdown()
    return done.stdout


def page_result(dom):
    """What the page printed, and the body's data attributes."""
    out = re.search(r'<pre id="out">(.*?)</pre>', dom, re.S)
    body = re.search(r"<body([^>]*)>", dom)
    attrs = dict(re.findall(r'data-(\w+)="([^"]*)"', body.group(1))) if body else {}
    return (html.unescape(out.group(1)) if out else None), attrs


MODES = ["worker", "jspi", "c"]
FILES = {"worker": ["coi.js", "index.html"], "jspi": ["index.html"], "c": ["index.html"]}


def compare(mfc, name, src, tmp, mode, isolated=True):
    native = os.path.join(tmp, name)
    page = os.path.join(tmp, f"{name}_{mode}")
    name = f"{name} ({mode}{'' if isolated else ', through coi.js'})"
    for args in ([src, "-o", native], [src, "--target", "web", "--web", mode, "-o", page]):
        done = subprocess.run([mfc, *args], capture_output=True, text=True)
        if done.returncode != 0:
            return [f"{name}: mfc {' '.join(args[1:])}: {done.stderr[:200]}"]
    base = os.path.splitext(os.path.basename(src))[0]
    if sorted(os.listdir(page)) != sorted(FILES[mode] + [base + ".wasm"]):
        return [f"{name}: the web build wrote {sorted(os.listdir(page))}"]
    want = subprocess.run([native], capture_output=True)
    got, attrs = page_result(browse(page, 30000, isolated=isolated))
    bad = []
    if attrs.get("done") != "1":
        bad.append(f"{name}: the page did not finish: {attrs}")
    if got != want.stdout.decode("utf-8", "replace"):
        bad.append(f"{name}: the page printed {got!r:.200}, natively {want.stdout!r:.200}")
    if attrs.get("status") != str(want.returncode):
        bad.append(f"{name}: the page ended with status {attrs.get('status')}, natively {want.returncode}")
    return bad


def fire_frames(mfc, recorder, tmp, mode):
    """Fire's first FRAMES frames, natively and in the page, that leaving the page quits it, and that the page draws on the screen's clock too."""
    src = os.path.join(ROOT, "examples", "fire.mfahr")
    nfb = os.path.join(tmp, "fire.nfb")
    page = os.path.join(tmp, f"fire_{mode}")
    for args in ([src, "--nfb", "-o", nfb], [src, "--target", "web", "--web", mode, "-o", page]):
        done = subprocess.run([mfc, *args], capture_output=True, text=True)
        if done.returncode != 0:
            return [f"fire ({mode}): mfc {' '.join(args[1:])}: {done.stderr[:200]}"]
    # A program is a runner, its bytecode, the bytecode's length and the magic, as host/mfrun.h says.
    with open(recorder, "rb") as f, open(nfb, "rb") as g:
        code = g.read()
        image = f.read() + code + len(code).to_bytes(8, "little") + b"MFAHRBIN"
    native = os.path.join(tmp, "fire_record")
    with open(native, "wb") as f:
        f.write(image)
    os.chmod(native, 0o755)
    want = subprocess.run([native], capture_output=True, text=True, env=dict(os.environ, MF_FRAMES=str(FRAMES)), timeout=600)
    want_hashes = [l.split()[2] for l in want.stderr.splitlines() if l.startswith("frame ")]
    bad = []
    if want.returncode != 0 or len(want_hashes) != FRAMES:
        bad.append(f"fire natively: exit {want.returncode}, {len(want_hashes)} frames: {want.stderr[-200:]}")
    _, attrs = page_result(browse(page, 60000, f"?frames={FRAMES}"))
    got_hashes = attrs.get("hashes", "").split()
    if got_hashes != want_hashes:
        first = next((i for i in range(min(len(got_hashes), len(want_hashes))) if got_hashes[i] != want_hashes[i]), None)
        bad.append(f"fire ({mode}): {len(got_hashes)} frames in the page, {len(want_hashes)} natively, first difference at {first}")
    if attrs.get("done") != "1" or attrs.get("status") != str(want.returncode):
        bad.append(f"fire ({mode}): the page ended {attrs.get('status')} after its quit, natively {want.returncode}")
    # Leaving the page, once it has shown a frame: the program must have had its quit and ended before the pagehide handler returns, as
    # nothing runs after it. A jspi page cannot wait for that.
    if mode != "jspi":
        leave = os.path.join(tmp, f"fire_leave_{mode}")
        shutil.copytree(page, leave)
        with open(os.path.join(leave, "index.html"), "a") as f:
            f.write('<script>{ const b = document.body.dataset, wait = setInterval(() => { if (!b.frames) return; clearInterval(wait); '
                    'b.before = b.done || "0"; dispatchEvent(new Event("pagehide")); b.left = b.done || "0"; }, 20); }</script>')
        _, attrs = page_result(browse(leave, 8000))
        if (attrs.get("before"), attrs.get("left"), attrs.get("status")) != ("0", "1", "0"):
            bad.append(f"fire ({mode}): leaving the page did not end the program with its quit: {attrs}")
    dom = browse(page, 5000)
    _, attrs = page_result(dom)
    if re.search(r'<canvas id="screen"[^>]*hidden', dom) or int(attrs.get("frames", "0")) < 2:
        bad.append(f"fire ({mode}): on the screen's clock, the canvas did not open or show frames: {attrs}")
    return bad


def main():
    mfc = os.path.abspath(sys.argv[1])
    if not os.access(CHROME, os.X_OK):
        print(f"FAIL web: no browser at {CHROME}; set CHROME")
        return 1
    if shutil.which("node") is None:
        print("FAIL web: no node, which tests/browse.mjs needs")
        return 1
    bad = []
    with tempfile.TemporaryDirectory() as tmp:
        default = os.path.join(tmp, "default")
        done = subprocess.run([mfc, os.path.join(ROOT, "examples", "life.mfahr"), "--target", "web", "-o", default], capture_output=True)
        if done.returncode != 0 or sorted(os.listdir(default)) != ["coi.js", "index.html", "life.wasm"]:
            bad.append("without --web, mfc did not write a worker page")
        for mode in MODES:
            bad += compare(mfc, "life", os.path.join(ROOT, "examples", "life.mfahr"), tmp, mode)
            for name, text in PROGRAMS.items():
                src = os.path.join(tmp, name + ".mfahr")
                with open(src, "w") as f:
                    f.write(text)
                bad += compare(mfc, name, src, tmp, mode)
            bad += fire_frames(mfc, sys.argv[2], tmp, mode)
        bad += compare(mfc, "life", os.path.join(ROOT, "examples", "life.mfahr"), tmp, "worker", isolated=False)
    if bad:
        print("FAIL web:\n  " + "\n  ".join(bad))
        return 1
    print(f"PASS web, in {', '.join(MODES)}: life and {len(PROGRAMS)} more print and end in the browser as natively; fire's first {FRAMES} "
          "frames are the native ones; a worker page isolates itself through coi.js")
    return 0


if __name__ == "__main__":
    sys.exit(main())
