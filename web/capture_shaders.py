#!/usr/bin/env python3
"""List the shaders an exported page compiles, for the page to compile ahead (web/shell.html).

Godot compiles a shader as it meets it and waits for each before the next, which on a first visit
takes most of a minute. The browser can compile many at once, and keeps what it has compiled, but only
if it is given the very text Godot will ask for later. So this plays the export in a headless Chrome,
once at each quality (scripts/quality.gd), notes every program Godot links while the island loads, and
writes shaders-high.json and shaders-low.json beside the page. It needs no GPU, and draws nothing.

Most lines are in many shaders, so a list holds each line once, and each shader as runs of them:
{"lines": [...], "shaders": [[first, count, first, count, ...], ...], "programs": [[vertex, fragment], ...]}

Usage: web/capture_shaders.py build/web     (CHROME=/path/to/chrome to pick the browser)
"""
import concurrent.futures
import http.server
import json
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import threading

QUALITIES = ("high", "low")
TIMEOUT = 300  # seconds
CHROMES = ("google-chrome", "google-chrome-stable", "chromium", "chromium-browser",
    "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")

# Notes each program's shaders as it is linked, and sends them all once the page has started the game
# and drawn a while with nothing new.
HOOK = """<script>
{
	const gl = WebGL2RenderingContext.prototype;
	const { shaderSource, attachShader, linkProgram } = gl;
	const text = new WeakMap(), parts = new WeakMap(), programs = [];
	let quiet = 0;
	gl.shaderSource = function (shader, source) {
		text.set(shader, source);
		return shaderSource.call(this, shader, source);
	};
	gl.attachShader = function (program, shader) {
		const pair = parts.get(program) || {};
		pair[this.getShaderParameter(shader, this.SHADER_TYPE) === this.VERTEX_SHADER ? 'vertex' : 'fragment'] = text.get(shader);
		parts.set(program, pair);
		return attachShader.call(this, program, shader);
	};
	gl.linkProgram = function (program) {
		const pair = parts.get(program);
		programs.push([pair.vertex, pair.fragment]);
		quiet = 0;
		return linkProgram.call(this, program);
	};
	// Drawing in software would take minutes, and only what is compiled for it matters.
	for (const draw of ['drawArrays', 'drawElements', 'drawArraysInstanced', 'drawElementsInstanced', 'blitFramebuffer']) {
		gl[draw] = () => {};
	}
	const frame = () => {
		if (programs.length && !document.getElementById('status') && ++quiet > 30) {
			fetch('/captured', { method: 'POST', body: JSON.stringify(programs) });
		} else {
			requestAnimationFrame(frame);
		}
	};
	requestAnimationFrame(frame);
}
</script>
"""


def find_chrome():
    named = os.environ.get("CHROME")
    for name in (named,) if named else CHROMES:
        path = shutil.which(name)
        if path:
            return path
    sys.exit("capture_shaders: no Chrome found: set CHROME")


def packed(programs):
    lines, at, shaders, shader_at = [], {}, [], {}

    def add(source):
        if source not in shader_at:
            runs = []
            for line in source.split("\n"):
                if line not in at:
                    at[line] = len(lines)
                    lines.append(line)
                if runs and runs[-2] + runs[-1] == at[line]:
                    runs[-1] += 1
                else:
                    runs += [at[line], 1]
            shader_at[source] = len(shaders)
            shaders.append(runs)
        return shader_at[source]

    pairs = list(dict.fromkeys((add(vertex), add(fragment)) for vertex, fragment in programs))
    return {"lines": lines, "shaders": shaders, "programs": pairs}


def capture(chrome, root, quality):
    got = []
    done = threading.Event()

    class Handler(http.server.SimpleHTTPRequestHandler):
        def __init__(self, *args):
            super().__init__(*args, directory=str(root))

        def log_message(self, *args):
            pass

        def do_GET(self):
            if self.path.split("?")[0] != "/":
                return super().do_GET()
            page = (root / "index.html").read_text().replace("<head>", "<head>" + HOOK, 1).encode()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(page)))
            self.end_headers()
            self.wfile.write(page)

        def do_POST(self):
            got.extend(json.loads(self.rfile.read(int(self.headers["Content-Length"]))))
            self.send_response(204)
            self.end_headers()
            done.set()

    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as profile:
        browser = subprocess.Popen([chrome, "--headless=new", "--user-data-dir=" + profile, "--no-first-run",
            "--no-sandbox", "--mute-audio", "--window-size=320,200", "--use-angle=swiftshader",
            "--enable-unsafe-swiftshader", "http://127.0.0.1:%d/?quality=%s" % (server.server_port, quality)],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            finished = done.wait(TIMEOUT)
        finally:
            browser.terminate()
            browser.wait()
            server.shutdown()
    if not finished:
        raise RuntimeError("the page did not start at ?quality=%s in %d s" % (quality, TIMEOUT))
    out = root / ("shaders-%s.json" % quality)
    result = packed(got)
    out.write_text(json.dumps(result, separators=(",", ":")))
    return "    %s: %d programs, %d KB" % (out.name, len(result["programs"]), out.stat().st_size // 1024)


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    root = pathlib.Path(sys.argv[1]).resolve()
    chrome = find_chrome()
    for quality in QUALITIES:  # the page would compile an old list first
        (root / ("shaders-%s.json" % quality)).unlink(missing_ok=True)
    with concurrent.futures.ThreadPoolExecutor() as pool:
        for line in pool.map(lambda quality: capture(chrome, root, quality), QUALITIES):
            print(line)


if __name__ == "__main__":
    main()
