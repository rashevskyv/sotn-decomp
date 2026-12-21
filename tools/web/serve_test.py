#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Offline test of tools/web/serve.py: the safety checks. Stdlib only."""
import base64
import http.client
import json
import os
import shutil
import sys
import tempfile
import threading
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = tempfile.mkdtemp(prefix="sotn_serve_test_")
os.environ["SOTN_WEB_OUT"] = OUT
os.environ["SOTN_WEB_DATA"] = os.path.join(OUT, "data")
sys.dont_write_bytecode = True
sys.path.insert(0, HERE)
import serve  # noqa: E402

JSON = {"Content-Type": "application/json"}
PATCH = {"format": "sotn-room-patch", "version": 2, "tiles": [], "entities": []}


def png(n):
    return "data:image/png;base64," + base64.b64encode(b"\x89PNG" + b"0" * n).decode()


class ServeTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.srv = serve.http.server.ThreadingHTTPServer(("127.0.0.1", 0), serve.Handler)
        cls.port = cls.srv.server_address[1]
        threading.Thread(target=cls.srv.serve_forever, daemon=True).start()

    @classmethod
    def tearDownClass(cls):
        cls.srv.shutdown()
        cls.srv.server_close()
        shutil.rmtree(OUT, ignore_errors=True)

    def req(self, method, path, body=None, headers=None, host=None):
        c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=10)
        h = {"Host": host or "127.0.0.1:%d" % self.port}
        h.update(headers or {})
        c.putrequest(method, path, skip_host=True, skip_accept_encoding=True)
        for k, v in h.items():
            c.putheader(k, v)
        data = body if isinstance(body, bytes) else json.dumps(body).encode() if body is not None else b""
        if method == "POST":
            c.putheader("Content-Length", str(len(data)))
        c.endheaders(data)
        r = c.getresponse()
        text = r.read()
        c.close()
        return r.status, text

    def post(self, path, body, **kw):
        return self.req("POST", path, body, headers=kw.pop("headers", JSON), **kw)

    def test_traversal(self):
        for p in ("/data/../../../../etc/passwd", "/data/%2e%2e/%2e%2e/etc/passwd",
                  "/build/%2e%2e/%2e%2e/etc/passwd", "/..%2f..%2fetc/passwd",
                  "/inbox/../../../etc/passwd"):
            code, text = self.req("GET", p)
            self.assertNotIn(b"root:", text, p)
            self.assertNotEqual(code, 200, p)

    def test_host(self):
        self.assertEqual(self.req("GET", "/inbox")[0], 200)
        self.assertEqual(self.req("GET", "/inbox", host="localhost:%d" % self.port)[0], 200)
        for host in ("evil.example", "evil.example:%d" % self.port, "127.0.0.1", "localhost:1"):
            self.assertEqual(self.req("GET", "/inbox", host=host)[0], 403, host)
            self.assertEqual(self.post("/patch", PATCH, host=host)[0], 403, host)

    def test_origin(self):
        ok = "http://127.0.0.1:%d" % self.port
        self.assertEqual(self.post("/patch", PATCH, headers=dict(JSON, Origin=ok))[0], 200)
        for origin in ("http://evil.example", "null", "http://127.0.0.1:1"):
            code, _ = self.post("/patch", PATCH, headers=dict(JSON, Origin=origin))
            self.assertEqual(code, 403, origin)

    def test_content_type(self):
        for h in ({}, {"Content-Type": "text/plain"},
                  {"Content-Type": "application/x-www-form-urlencoded"}):
            self.assertEqual(self.post("/patch", PATCH, headers=h)[0], 415, h)

    def test_body_checks(self):
        self.assertEqual(self.post("/patch", [1, 2])[0], 400)  # not an object
        self.assertEqual(self.post("/inbox", "text")[0], 400)
        self.assertEqual(self.post("/inbox", b"{nope")[0], 400)
        self.assertEqual(self.post("/inbox", {"json": [1]})[0], 400)
        self.assertEqual(self.post("/inbox", {"json": {}, "png": 5})[0], 400)
        self.assertEqual(self.post("/inbox", {"json": {}, "png": "data:image/png;base64,@@@"})[0], 400)
        self.assertEqual(self.post("/other", {})[0], 400)

    def test_patch(self):
        """A patch is checked before it is saved; a stage patch gets the stage in its name."""
        good = dict(PATCH, tiles=[[1, 10, 0, 10, 22, 1186, 1167]],
                    entities=[[1, 10, 0, 1, 20481, 192, 303, 222, 283]])
        code, text = self.post("/patch", good)
        self.assertEqual(code, 200)
        self.assertRegex(json.loads(text)["file"], r"^patches/\d{8}-\d{6}-\d{3}\.json$")
        code, text = self.post("/patch", dict(good, name="NO1"))
        self.assertEqual(code, 200)
        file = json.loads(text)["file"]
        self.assertRegex(file, r"^patches/\d{8}-\d{6}-\d{3}-no1\.json$")
        with open(os.path.join(OUT, file), encoding="utf-8") as f:
            self.assertEqual(json.load(f), dict(good, name="NO1"))
        for bad in ({"tiles": []}, dict(good, version=1), dict(good, name="../../x"),
                    dict(good, name="no1"), dict(good, tiles=[[1, 10, 0, 10, 22, 1186]]),
                    dict(good, tiles=[[1, 10, 0, 10, 22, 65536, 0]]),
                    dict(good, tiles=[[1, 10, 0, 10, 22, 1.5, 0]]),
                    dict(good, entities=[{"stage": 1}]),
                    dict(good, entities=[[1, 10, 3, 1, 0, 1, 1, 1, 1]]),
                    dict(good, entities=[[1, 10, 0, 0, 0, 1, 1, 1, 1]]),
                    dict(good, name="NO1", tiles=good["tiles"] + [[2, 0, 0, 1, 1, 5, 6]]),
                    dict(good, base="5"), dict(good, base=-1),  # "base": the built-in rows
                    dict(good, extra=1), dict(good, note="x")):  # a key that is no part of it
            code, text = self.post("/patch", bad)
            self.assertEqual(code, 400, bad)
        self.assertEqual(self.post("/patch", dict(good, base=123456))[0], 200)
        self.assertIn(b"unknown key: extra", self.post("/patch", dict(good, extra=1))[1])
        self.assertEqual(self.post("/inbox", {"json": {}, "png": "", "more": 1})[0], 400)
        self.assertLessEqual(set(os.listdir(OUT)), {"inbox", "patches"})  # nothing elsewhere
        self.assertEqual(sum(n.endswith("-no1.json") for n in os.listdir(os.path.join(OUT, "patches"))), 1)

    def test_big_png(self):
        self.assertEqual(self.post("/inbox", {"json": {"note": "ok"}, "png": png(1000)})[0], 200)
        code, _ = self.post("/inbox", {"json": {}, "png": png(5 << 20)})
        self.assertEqual(code, 413)
        c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=10)  # only the claim
        c.putrequest("POST", "/inbox", skip_host=True)
        c.putheader("Host", "127.0.0.1:%d" % self.port)
        c.putheader("Content-Type", "application/json")
        c.putheader("Content-Length", str(serve.MAX_POST + 1))
        c.endheaders()
        self.assertEqual(c.getresponse().status, 413)
        c.close()

    def test_names_unique_and_cap(self):
        names = set()
        for _ in range(20):
            code, text = self.post("/inbox", {"json": {"note": "n"}})
            self.assertEqual(code, 200)
            names.add(json.loads(text)["file"])
        self.assertEqual(len(names), 20)
        old = serve.MAX_FILES
        try:
            serve.MAX_FILES = len(os.listdir(os.path.join(OUT, "inbox")))
            self.assertEqual(self.post("/inbox", {"json": {"note": "full"}})[0], 507)
            serve.MAX_FILES = old
            serve.MAX_BYTES = 10
            self.assertEqual(self.post("/patch", PATCH)[0], 507)
        finally:
            serve.MAX_FILES = old
            serve.MAX_BYTES = 50 << 20


if __name__ == "__main__":
    unittest.main()
