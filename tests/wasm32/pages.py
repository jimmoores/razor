#!/usr/bin/env python3
#
#	pages.py -- programs of the wasm32 target as pages in a browser
#	Copyright (C) 2026 The Razor developers
#
#	This program is free software; you can redistribute it and/or modify
#	it under the terms of the GNU General Public License as published by
#	the Free Software Foundation; either version 2 of the License, or
#	(at your option) any later version.
#
#	This program is distributed in the hope that it will be useful,
#	but WITHOUT ANY WARRANTY; without even the implied warranty of
#	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
#	GNU General Public License for more details.
#
#	You should have received a copy of the GNU General Public License
#	along with this program; if not, write to the Free Software
#	Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
#
#	usage: pages.py [OPTION...] [STEP...]     (options: see wasmtest.py)
#
#	What the other tests of this directory do not check of a page (they
#	check the state and the status line for every way a program ends,
#	the terminal, pastes, timers and plug-ins).  Steps (all of them when
#	none is named):
#	  ends     a program that ends at once; the Stop button while a
#	           program computes and while it sleeps; a page that is
#	           loaded again while its program runs
#	  tabs     two programs in two tabs at the same time
#	  forever  a program that prints without end: the page keeps a
#	           bounded number of lines and elements, and Stop ends it
#	  args     arguments in the address of the page
#	  files    the files of a page: those that were packed into it, to
#	           read and not to write
#	  served   the unpacked page from the development server
#	           (razor-serve.mjs), and that the server gives nothing from
#	           outside its directory
#
#	All of them need Chrome and are reported as skipped without one.
#
import http.client
import os
import re
import signal
import subprocess
import sys
import time

import wasmtest as t

STOPPED = "document.documentElement.dataset.razorState === 'exited'"


def one(d, program, what, **more):
	"""the page of PROGRAM in D, or None (reported as skipped)"""
	found = t.pages(d, [program + ".html"], **more)
	if found is None:
		t.skip("page: " + what, "no Chrome")
		return None
	return found[0]


#{{{  def step_ends ()
def step_ends():
	d = t.fresh("ends")
	built = [t.program(group, name + ".occ", where=d, html=True) is not None
		for (group, name) in (("pages", "nothing"), ("pages", "twice"), ("sched", "busy"), ("timers", "sleeper"))]
	if not all(built):
		return
	p = one(d, "nothing", "a program that ends at once")
	if p is None:
		return
	t.check(t.page_ended(p) and (p.get("text") or "").strip() == "" and p.get("line") == "exited with status 0",
		"page: a program that ends at once", "%s, status line %r" % (t.page_says(p), p.get("line")))
	# Stop while the program computes (busy.occ: three seconds) and while
	# it sleeps (sleeper.occ: two seconds before its first letter)
	for (name, shown, what) in (("busy", "busy", "computes"), ("sleeper", "", "sleeps")):
		steps = ([{"waitText": shown}] if shown else []) + [{"sleep": 400}, {"click": ".razor-stop"}, {"wait": STOPPED}]
		p = one(d, name, "the Stop button while a program " + what, steps=steps, name="stop-" + name)
		if p is None:
			return
		ok = t.page_ended(p) and p.get("line") == "stopped" and (p.get("text") or "").strip() == shown and p.get("seconds", 99) < 2.5
		t.check(ok, "page: the Stop button ends a program that %s, at once" % what,
			"%s, status line %r, %.1f s" % (t.page_says(p), p.get("line"), p.get("seconds", 0)))
	# the page is loaded again while the program waits: it starts afresh
	p = one(d, "twice", "a page that is loaded again", steps=[{"waitText": "start"}, {"sleep": 300}, {"reload": True}], name="reload")
	if p is None:
		return
	ok = t.page_ended(p) and t.page_lines(p) == ["start", "end"] and p.get("seconds", 0) >= 1.3
	t.check(ok, "page: loaded again while its program runs, the program starts afresh and ends", "%s, %.1f s" % (t.page_says(p), p.get("seconds", 0)))
#}}}
#{{{  def step_tabs ()
def step_tabs():
	d = t.fresh("tabs")
	built = [t.program(group, name + ".occ", where=d, html=True) is not None for (group, name) in (("sched", "busy"), ("timers", "ticks"))]
	if not all(built):
		return
	found = t.pages(d, ["busy.html", "ticks.html"], limit=30, together=True, name="tabs")
	if found is None:
		t.skip("page: two programs in two tabs", "no Chrome")
		return
	(busy, ticks) = found
	t.check(t.page_ended(busy) and t.page_lines(busy) == ["busy", "done"], "page: two tabs: the program that computes for three seconds", t.page_says(busy))
	# five waits of 100 ms beside the other tab's program
	t.check(t.page_ended(ticks) and t.page_lines(ticks) == ["....."] and ticks.get("seconds", 99) < 5.0,
		"page: two tabs: the program with five waits of 100 ms, meanwhile", "%s, %.1f s" % (t.page_says(ticks), ticks.get("seconds", 0)))
#}}}
#{{{  def step_forever ()
def step_forever():
	d = t.program("pages", "forever.occ", html=True)
	if d is None:
		return
	# the last line number, the lines the terminal keeps and the elements of the page
	sample = """(() => { const lines = window.razor.text(true).split('\\n').filter((l) => l !== '');
		const m = /^line (\\d+) /.exec(lines[lines.length - 2] || '');
		return { last: m ? Number(m[1]) : -1, kept: lines.length, elements: document.getElementsByTagName('*').length }; })()"""
	p = one(d, "forever", "a program that prints without end", limit=30,
		steps=[{"sleep": 2000}, {"eval": sample}, {"sleep": 3000}, {"eval": sample}, {"click": ".razor-stop"}, {"wait": STOPPED}])
	if p is None:
		return
	values = p.get("values") or []
	if len(values) != 2 or not all(isinstance(v, dict) for v in values):
		t.check(False, "page: a program that prints without end", "nothing was measured: %s" % t.page_says(p))
		return
	(first, second) = values
	said = "after 2 s line %d, %d lines kept, %d elements; after 5 s line %d, %d lines kept, %d elements" % (
		first["last"], first["kept"], first["elements"], second["last"], second["kept"], second["elements"])
	t.check(first["last"] > 2000 and second["last"] > first["last"] + 2000, "page: a program that prints without end goes on printing", said)
	t.check(second["kept"] <= first["kept"] and second["kept"] < 2000 and second["elements"] <= first["elements"] + 10,
		"page: ... and the page keeps a bounded number of lines and elements", said)
	t.check(t.page_ended(p) and p.get("line") == "stopped", "page: ... and the Stop button ends it", "state %s, status %s, status line %r" % (p.get("state"), p.get("status"), p.get("line")))
#}}}
#{{{  def step_args ()
def step_args():
	d = t.program("pages", "args.occ", html=True)
	if d is None:
		return
	r = t.run(["./args", "one", "two words", "3"], d, t.launcher_env(), name="launcher")
	t.expect_run("launcher: the arguments of the command line", r, out=b"arguments: [one two words 3]\n")
	p = one(d, "args", "arguments in the address", query="?arg=one&arg=two%20words&arg=3")
	if p is not None:
		t.check(t.page_ended(p) and t.page_lines(p) == ["arguments: [one two words 3]"], "page: arguments in the address of the page (?arg=one&arg=two%20words&arg=3)", t.page_says(p))
		p = one(d, "args", "no arguments in the address")
	if p is not None:
		t.check(t.page_ended(p) and t.page_lines(p) == ["arguments: []"], "page: no arguments", t.page_says(p))
#}}}
#{{{  def step_files ()
def step_files():
	d = t.program("pages", "rdfile.occ", html=True)
	if d is None:
		return
	with open(os.path.join(d, "data.txt"), "w") as f:
		f.write("the first line of the file\nthe second\n")
	# from the command line the program has the files of its directory
	r = t.run(["./rdfile"], d, t.launcher_env(), name="launcher")
	t.expect_run("launcher: a program reads a file of its directory and writes one", r, out=b"read: [the first line of the file]\nnew.txt opened for writing\n")
	# a page has the files that were packed into it, and cannot write
	packer = os.path.join(t.opt.build, "runtime", "wasmhost", "razor-pack.mjs")
	r = t.run([t.opt.node, packer, "rdfile.wasm", "-o", "embedded.html", "--embed", "data.txt"], d, name="pack")
	if not t.check(r.status == 0 and os.path.exists(os.path.join(d, "embedded.html")), "pack a page with an embedded file", "status %s, %s" % (r.status, t.show(r.err, 200))):
		return
	found = t.pages(d, ["embedded.html", "rdfile.html"], name="files")
	if found is None:
		t.skip("page: embedded files", "no Chrome")
		return
	(embedded, plain) = found
	t.check(t.page_ended(embedded) and t.page_lines(embedded) == ["read: [the first line of the file]", "cannot write new.txt"],
		"page: a program reads the file that was packed into its page; it cannot write one", t.page_says(embedded))
	t.check(t.page_ended(plain) and t.page_lines(plain) == ["cannot open data.txt", "cannot write new.txt"],
		"page: without embedded files there is nothing to open, and nothing can be written", t.page_says(plain))
#}}}
#{{{  def step_served ()
def step_served():
	d = t.fresh("served")
	if t.program("pages", "args.occ", where=d) is None:
		return
	# something next to the served directory that must stay out of reach
	with open(os.path.join(os.path.dirname(d), "served-secret.txt"), "w") as f:
		f.write("not for the browser\n")
	# ... also through links that lead out of the directory
	os.symlink(os.path.join("..", "served-secret.txt"), os.path.join(d, "leaves.txt"))
	os.symlink("..", os.path.join(d, "up"))
	server = subprocess.Popen([t.opt.node, os.path.join(t.opt.build, "runtime", "wasmhost", "razor-serve.mjs"), "--port", "0", d],
		stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, start_new_session=True)
	try:
		origin = None
		deadline = time.time() + 10
		while origin is None and time.time() < deadline:
			line = server.stdout.readline().decode("utf-8", "replace")
			if not line:
				break
			m = re.search(r"open (http://[^/\s]+)/", line)
			if m:
				origin = m.group(1)
		if not t.check(origin is not None, "the development server starts and says where it listens", origin or "no address"):
			return
		address = origin + "/razor/razor.html?wasm=/args.wasm&arg=served&arg=page"
		found = t.pages(d, [address], limit=20, name="served")
		if found is None:
			t.skip("page: the unpacked page from the development server", "no Chrome")
		else:
			t.check(t.page_ended(found[0]) and t.page_lines(found[0]) == ["arguments: [served page]"],
				"page: the unpacked page from the development server runs the program, with arguments", t.page_says(found[0]))
		# the server answers for its directory and for nothing else
		(host, port) = origin[len("http://"):].rsplit(":", 1)

		def get(path):
			c = http.client.HTTPConnection(host, int(port), timeout=10)
			try:
				c.request("GET", path)
				r = c.getresponse()
				return (r.status, r.read())
			finally:
				c.close()

		(status, body) = get("/args.wasm")
		t.check(status == 200 and body[:4] == b"\0asm", "the development server gives a file of its directory", "status %d, %d bytes" % (status, len(body)))
		for path in ("/../served-secret.txt", "/%2e%2e/served-secret.txt", "/..%2fserved-secret.txt", "/razor/../../served-secret.txt",
				"/razor/%2e%2e/%2e%2e/served-secret.txt", "//etc/passwd", "/%2e%2e/%2e%2e/%2e%2e/%2e%2e/%2e%2e/%2e%2e/etc/passwd",
				"/..\\served-secret.txt", "/args.wasm/../../served-secret.txt", "/leaves.txt", "/up/served-secret.txt"):
			(status, body) = get(path)
			t.check(status in (400, 403, 404) and b"not for the browser" not in body and b"root:" not in body,
				"the development server gives nothing from outside its directory: GET %s" % path, "status %d, %d bytes" % (status, len(body)))
	finally:
		try:
			os.killpg(server.pid, signal.SIGKILL)
		except (ProcessLookupError, PermissionError):
			pass
		server.wait()
		server.stdout.close()
#}}}

STEPS = [("ends", step_ends), ("tabs", step_tabs), ("forever", step_forever), ("args", step_args), ("files", step_files), ("served", step_served)]

if __name__ == "__main__":
	wanted = t.begin("pages")
	for a in wanted:
		if a not in [s for (s, f) in STEPS]:
			sys.exit("pages.py: do not know %s (see the head of the script)" % a)
	for (name, function) in STEPS:
		if not wanted or name in wanted:
			function()
	sys.exit(t.end())
