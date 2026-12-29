"""Triforce.exe --mcp (host/hos_mcp.c) against the real bridge with a fake level editor: tests/hos_mcp_test.c is built with
host/hos_mcp.c and host/control.c (HOS_CONTROL_NO_GAME). One process runs the MCP server on its stdin and stdout, as an AI
client starts it; another serves the bridge. Checked: initialize (the protocol version asked for, or the newest), ping,
tools/list (the eleven tools, each with a schema), a call with no game running (an error result, the server stays up), a call
round trip, the editor closed, the editor's own error, the AI link off, look's pictures as image blocks, a call too long,
bad JSON, an unknown method, and nothing on stdout but the protocol's lines.

python -I -B tests/test_hos_mcp.py [--cc gcc]
"""
import argparse
import base64
import json
import os
import queue
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

RUN_ALL_ARGS = ["--cc", "gcc"]

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ["status", "guide", "layout", "dress", "look", "read", "models", "ground", "request", "undo", "redo"]
FAILS = []


def check(ok, what):
    if not ok:
        FAILS.append(what)
        print("FAIL: " + what)


class Server:
    def __init__(self, exe, env):
        self.p = subprocess.Popen([exe, "mcp"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, env=env)
        self.lines = queue.Queue()
        threading.Thread(target=self.pump, daemon=True).start()
        self.next = 0

    def pump(self):
        for line in self.p.stdout:
            self.lines.put(line)
        self.lines.put(None)

    def send(self, text):
        self.p.stdin.write(text.encode("utf-8") + b"\n")
        self.p.stdin.flush()

    def hear(self, seconds=20):
        line = self.lines.get(timeout=seconds)
        if line is None:
            raise RuntimeError("the server closed its output")
        return json.loads(line.decode("utf-8"))

    def ask(self, method, params=None, seconds=20):
        self.next += 1
        msg = {"jsonrpc": "2.0", "id": self.next, "method": method}
        if params is not None:
            msg["params"] = params
        self.send(json.dumps(msg))
        reply = self.hear(seconds)
        check(reply.get("id") == self.next and reply.get("jsonrpc") == "2.0", "%s: the reply's id or jsonrpc" % method)
        return reply

    def call(self, name, arguments=None, seconds=20):
        params = {"name": name}
        if arguments is not None:
            params["arguments"] = arguments
        return self.ask("tools/call", params, seconds).get("result", {})


def text_of(result):
    return " ".join(c.get("text", "") for c in result.get("content", []) if c.get("type") == "text")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cc", default="gcc")
    a = p.parse_args()
    windows = os.name == "nt"
    short = windows or len(tempfile.gettempdir()) <= 48 or not os.path.isdir("/tmp")
    with tempfile.TemporaryDirectory(prefix="mcp-", dir=None if short else "/tmp") as tmp:
        exe = os.path.join(tmp, "hos_mcp_test.exe" if windows else "hos_mcp_test")
        libs = ["-ladvapi32"] if windows else ["-lpthread", "-lm"]
        warnings = ["-Wno-format-truncation"] if "clang" not in Path(a.cc).name else []
        subprocess.run([a.cc, "-std=c11", "-O1", "-g", "-Wall", "-Wextra", "-Werror", "-Wno-missing-field-initializers",
                        "-D_GNU_SOURCE", "-D_CRT_SECURE_NO_WARNINGS", "-DHOS_CONTROL_NO_GAME", "-I", str(ROOT / "host"),
                        str(ROOT / "tests" / "hos_mcp_test.c"), str(ROOT / "host" / "hos_mcp.c"),
                        str(ROOT / "host" / "control.c"), "-o", exe] + warnings + libs, check=True)
        pipe = "triforce-mcp-test-%d" % os.getpid() if windows else os.path.join(tmp, "control.sock")
        picture = os.path.join(tmp, "look.png").replace("\\", "/")
        env = dict(os.environ)
        env["HOS_CONTROL"] = pipe
        env.pop("HOS_CONTROL_MEM", None)
        s = Server(exe, env)
        game = None
        try:
            r = s.ask("initialize", {"protocolVersion": "2025-03-26", "capabilities": {}, "clientInfo": {"name": "t", "version": "0"}})
            check(r["result"]["protocolVersion"] == "2025-03-26" and "tools" in r["result"]["capabilities"] and
                  r["result"]["serverInfo"]["name"], "initialize: a known older version is kept")
            r = s.ask("initialize", {"protocolVersion": "2099-01-01", "capabilities": {}})
            check(r["result"]["protocolVersion"] == "2025-06-18", "initialize: an unknown version gets 2025-06-18")
            s.send(json.dumps({"jsonrpc": "2.0", "method": "notifications/initialized"}))
            check(s.ask("ping").get("result") == {}, "ping (and no reply to the notification before it)")
            listed = s.ask("tools/list")["result"]["tools"]
            check([t["name"] for t in listed] == TOOLS, "tools/list: the eleven tools")
            check(all(t["inputSchema"]["type"] == "object" and len(t["description"]) > 20 for t in listed),
                  "tools/list: each tool has a schema and a description")
            r = s.call("status")
            check(r.get("isError") is True and "does not answer" in text_of(r), "no game running: an error result")
            check(s.ask("ping").get("result") == {}, "the server stays up after a call with no game")

            game = subprocess.Popen([exe, "serve", pipe, picture], stdout=subprocess.PIPE, env=env)
            check(game.stdout.readline().strip() == b"serving", "the fake game serves")
            r = s.call("layout", {"features": [{"kind": "path", "name": "gorge \u00e9\n\"x\""}], "deadline_ms": 5000})
            got = json.loads(text_of(r))
            check(r.get("isError") is False and got["op"] == "layout" and
                  got["args"]["features"][0]["name"] == "gorge \u00e9\n\"x\"", "a call round trip keeps the arguments")
            r = s.call("status")
            texts = [c.get("text", "") for c in r.get("content", []) if c.get("type") == "text"]
            check(r.get("isError") is False and len(texts) == 2 and json.loads(texts[0]) == {"op": "status", "args": {}},
                  "a call with no arguments")
            check(len(texts) == 2 and "--watch-send" in texts[1] and "call request" in texts[1], "status: the Send to AI watch line")
            r = s.call("undo")
            check(r.get("isError") is True and "not open" in text_of(r), "the editor closed: an error result")
            r = s.call("dress")
            check(r.get("isError") is True and "no_layout" in text_of(r) and "send a layout first" in text_of(r),
                  "the editor's own error: an error result with its words")
            r = s.call("look")
            images = [c for c in r.get("content", []) if c.get("type") == "image"]
            check(r.get("isError") is False and len(images) == 1 and images[0]["mimeType"] == "image/png" and
                  base64.b64decode(images[0]["data"]) == b"\x89PNG\r\n\x1a\n", "look: the picture comes as an image block")
            check("could not be opened" in text_of(r), "look: a picture that is not there is named")
            r = s.call("models", {"place": ["x" * 70000]})
            check(r.get("isError") is True and "too long" in text_of(r), "a call too long: an error result")
            r = s.call("fly")
            check(r.get("isError") is True, "an unknown tool: an error result")
            game.kill()
            game.wait()
            game = subprocess.Popen([exe, "serve", pipe, picture, "off"], stdout=subprocess.PIPE, env=env)
            check(game.stdout.readline().strip() == b"serving", "the fake game serves again")
            r = s.call("status")
            check(r.get("isError") is True and "AI link" in text_of(r), "the AI link off: an error result")

            s.send("{not json")
            r = s.hear()
            check(r.get("error", {}).get("code") == -32700 and r.get("id") is None, "bad JSON: a parse error")
            r = s.ask("resources/list")
            check(r.get("error", {}).get("code") == -32601, "an unknown method: method not found")
            s.p.stdin.close()
            check(s.p.wait(timeout=10) == 0, "the server ends when its input closes")
            check(s.lines.get(timeout=5) is None, "nothing more on stdout")
        finally:
            if game:
                game.kill()
                game.wait()
            if s.p.poll() is None:
                s.p.kill()
    return 1 if FAILS else 0


if __name__ == "__main__":
    rc = main()
    print("PASS: --mcp serves the eleven editor tools over stdio and passes each call to the game's pipe" if not rc else
          "%d failed" % len(FAILS))
    sys.exit(rc)
