#!/usr/bin/env python3
#
#	light.py -- the first programs of the WebAssembly (wasm32) target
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
#	usage: light.py [OPTION...] [STEP...]      (options: see wasmtest.py)
#
#	Steps (all of them when none is named):
#	  skip      a program that only does SKIP ends with status 0
#	  hello     hello world with the course library, byte for byte: under
#	            the launcher, as a WASI command, as a packed page
#	  trivial   the twelve programs of tests/trivial against the
#	            transcripts of a native build (light/trivial-native)
#	  module    what a module linked by the driver exports and imports
#	  commstime commstime runs, and the time of a loop is plausible
#	  echo      keyboard echo: through a pipe, and with keys typed in the page
#	  cgtests   cgtest00 and cgtest01 with the numbers of checks they must make
#	  more      deadlock, STOP, a timer, keyboard and timer in one ALT,
#	            standard input left alone, PROCs that only rename other PROCs
#
import json
import os
import re
import shlex
import shutil
import subprocess
import sys

import wasmtest as t
from wasmtest import opt

HELLO = b"Hello World\r\n"

# name and kind of every export of a program, and the one module it imports from
EXPORTS = sorted([
	["memory", "memory"],
	["_start", "function"],
	["razor_abi", "function"],
	["razor_host_init", "function"],
	["razor_run", "function"],
	["razor_wake_delay_us", "function"],
	["razor_event", "function"],
	["razor_waiting", "function"],
])
IMPORT_MODULE = "wasi_snapshot_preview1"

TRIVIAL = [
	"justskip", "loop", "skip", "skip_no_loop", "test", "test_bounds", "test_hello",
	"test_hex", "test_nested", "test_params", "test_proc", "test_s1",
]

modules = []


#{{{  def step_skip ()
def step_skip():
	d = t.fresh("skip")
	shutil.copy(os.path.join(opt.src, "tests", "trivial", "justskip.occ"), d)
	if not t.check(t.razor(d, "justskip", "justskip.occ"), "build justskip.occ with razor --in-tree"):
		return
	modules.append(os.path.join(d, "justskip.wasm"))
	t.expect_run("./justskip under the node launcher", t.run(["./justskip"], d, t.launcher_env()))
	# the launcher finds its module beside itself, wherever the two are moved to
	moved = os.path.join(d, "moved here")
	os.makedirs(moved)
	shutil.copy(os.path.join(d, "justskip"), os.path.join(moved, "skipped"))
	shutil.copy(os.path.join(d, "justskip.wasm"), os.path.join(moved, "skipped.wasm"))
	t.expect_run("the launcher and its module, renamed and moved (\"moved here/skipped\")",
		t.run([os.path.join("moved here", "skipped")], d, t.launcher_env(), name="moved"))
#}}}
#{{{  def step_hello ()
def step_hello():
	d = t.fresh("hello")
	shutil.copy(os.path.join(opt.src, "examples", "course", "examples", "hello_world.occ"), d)
	if not t.check(t.occbuild(d, "hello_world.occ", html=True), "build hello_world.occ with occbuild --in-tree and razor --html"):
		return
	modules.append(os.path.join(d, "hello_world.wasm"))
	for host in t.hosts():
		t.expect_run("hello_world, %s" % host.name, t.run(host.command("hello_world"), d, host.env, name=host.tag), out=HELLO)
	t.skipped_hosts("hello_world")
	if not t.check(os.path.exists(os.path.join(d, "hello_world.html")), "razor --html wrote hello_world.html"):
		return
	found = t.pages(d, ["hello_world.html"])
	if found is None:
		t.skip("hello_world.html in headless Chrome", "no Chrome")
		return
	p = found[0]
	t.check(p.get("state") == "exited" and p.get("status") == 0 and p.get("text", "").strip() == "Hello World" and not p.get("errors"),
		"hello_world.html in headless Chrome", "state %s, status %s, the terminal shows %r, errors %s" % (
			p.get("state"), p.get("status"), p.get("text"), p.get("errors") or p.get("error") or "none"))
#}}}
#{{{  def step_trivial ()
def step_trivial():
	d = t.fresh("trivial")
	ref = os.path.join(t.HERE, "light", "trivial-native")
	env = t.launcher_env()
	for name in TRIVIAL:
		shutil.copy(os.path.join(opt.src, "tests", "trivial", name + ".occ"), d)
		if not t.razor(d, name, name + ".occ"):
			t.check(False, name, "does not build: see %s" % os.path.join(d, "build-" + name + ".log"))
			continue
		with open(os.path.join(ref, name + ".out"), "rb") as f:
			out = f.read()
		if name == "test_params":
			# copies its input to the error stream for ever; at the end of
			# the input that is the byte 255, without end (a native program
			# writes megabytes of them in a few seconds)
			r = t.run(["./" + name], d, env, name=name, limit=3)
			ok = r.status is None and r.out == out and len(r.err) > 0 and r.err == b"\xff" * len(r.err)
			t.check(ok, name, "status %s (expected: still running after 3 s), stdout %s, stderr %d bytes, %s" % (
				"TIME LIMIT" if r.status is None else r.status, t.show(r.out, 20), len(r.err),
				"all 255" if r.err == b"\xff" * len(r.err) else "NOT all 255"))
			# and with three bytes of input before its end: both streams
			# get them, and the screen process takes each 255 for "flush"
			r = t.run(["./" + name], d, env, name=name + "-abc", limit=2, stdin=b"abc")
			rest = r.err[3:]
			ok = r.status is None and r.out == b"abc" and r.err[:3] == b"abc" and len(rest) > 0 and rest == b"\xff" * len(rest)
			t.check(ok, name + " with the input abc", "status %s (expected: still running after 2 s), stdout %s, stderr %s then %d bytes, %s" % (
				"TIME LIMIT" if r.status is None else r.status, t.show(r.out, 20), t.show(r.err[:3]), len(rest),
				"all 255" if rest == b"\xff" * len(rest) else "NOT all 255"))
			continue
		with open(os.path.join(ref, name + ".err"), "rb") as f:
			err = f.read()
		if name == "test_proc":
			# the native program loses the last byte it wrote before it
			# ended (the error stream's process is not drained at
			# shutdown there); the program writes this newline
			err += b"\n"
		t.expect_run(name, t.run(["./" + name], d, env, name=name, limit=10), out=out, err=err)
#}}}
#{{{  def step_module ()
def step_module():
	if not modules:
		t.check(False, "exports and imports of a module", "no module: the steps skip and hello make them")
	for module in modules:
		name = os.path.basename(module)
		text = subprocess.check_output([opt.node, os.path.join(t.HERE, "light", "exports.mjs"), module])
		got = json.loads(text.decode())
		t.check(sorted(got["exports"]) == EXPORTS, "exports of %s" % name, " ".join("%s:%s" % (n, k) for (n, k) in got["exports"]))
		imported = sorted(set(i[0] for i in got["imports"]))
		kinds = sorted(set(i[2] for i in got["imports"]))
		t.check(imported == [IMPORT_MODULE] and kinds == ["function"], "imports of %s" % name,
			"%d functions, from %s" % (len(got["imports"]), " ".join(imported)))
#}}}
#{{{  def step_commstime ()
def step_commstime():
	d = t.fresh("commstime")
	shutil.copy(os.path.join(opt.src, "examples", "course", "examples", "commstime.occ"), d)
	if not t.check(t.occbuild(d, "commstime.occ"), "build commstime.occ with occbuild --in-tree"):
		return
	# it asks "Sequential delta?" and then reports every million loops, for ever
	r = t.run(["./commstime"], d, t.launcher_env(), name="commstime", limit=8, stdin=b"y")
	text = r.out.decode("latin-1")
	loops = [int(n) for n in re.findall(r"Time per loop = (\d+) nanosecs", text)]
	values = [int(n) for n in re.findall(r"Last value received = (\d+)", text)]
	wrong = []
	if r.status is not None:
		wrong.append("ended with status %s" % r.status)
	if r.err:
		wrong.append("stderr %s" % t.show(r.err))
	if "Commstime starting ..." not in text:
		wrong.append("no start message")
	if len(loops) < 3:
		wrong.append("only %d reports in 8 s" % len(loops))
	# the numbers go round prefix -> delta -> succ; consume has seen 16 of
	# them before the first million it times
	if values != [1000015 + 1000000 * i for i in range(len(values))]:
		wrong.append("values received: %s" % values[:5])
	detail = ""
	if loops:
		ordered = sorted(loops)
		median = ordered[len(ordered) // 2]
		if not 10 <= median <= 5000:
			wrong.append("median time per loop %d ns is not plausible" % median)
		detail = "%d reports; time per loop: least %d ns, median %d ns, most %d ns" % (len(loops), ordered[0], median, ordered[-1])
	t.check(not wrong, "./commstime under the node launcher", "; ".join(wrong + [detail]))
#}}}
#{{{  def step_echo ()
def step_echo():
	d = t.program("light", "echoq.occ", html=True)
	if d is None:
		return
	slow = [(0, b"abc", b"abc"), (1.0, b"d", b"abcd"), (0.2, b"q", None)]
	for host in t.hosts():
		t.expect_run("%s, pipe, everything at once" % host.name,
			t.run(host.command("echoq"), d, host.env, name="pipe1-" + host.tag, stdin=b"hello\nq"), out=b"hello\nq")
		t.expect_run("%s, pipe, bytes after the q stay unread" % host.name,
			t.run(host.command("echoq"), d, host.env, name="pipe3-" + host.tag, stdin=b"aqzz"), out=b"aq")
		t.expect_run("%s, pipe, a slow writer: every byte is echoed when it comes" % host.name,
			t.run(host.command("echoq"), d, host.env, name="pipe2-" + host.tag, stdin=t.Typed(slow)), out=b"abcdq")
	t.skipped_hosts("keyboard echo through a pipe")
	running = "document.documentElement.dataset.razorState === 'running'"
	found = t.pages(d, ["echoq.html"], steps=[{"keys": "abc"}, {"waitText": "abc"}, {"eval": running},
		{"keys": "d"}, {"waitText": "abcd"}, {"eval": running}, {"keys": "q"}])
	if found is None:
		t.skip("echoq.html in headless Chrome, keys typed through DevTools", "no Chrome")
		return
	p = found[0]
	t.check(p.get("state") == "exited" and p.get("status") == 0 and p.get("text", "").strip() == "abcdq" and p.get("values") == [True, True],
		"echoq.html in headless Chrome, keys typed through DevTools", "state %s, status %s, the terminal shows %r, running while it waited: %s %s" % (
			p.get("state"), p.get("status"), p.get("text"), p.get("values"), p.get("why") or p.get("error") or ""))
#}}}
#{{{  def step_cgtests ()
def step_cgtests():
	d = os.path.join(opt.build, "tests", "cgtests")
	if not os.path.exists(os.path.join(d, "Makefile")):
		t.skip("cgtest00 and cgtest01", "tests/cgtests is not configured in this build tree")
		return
	with open(os.path.join(opt.src, "tests", "cgtests", "expected-counts")) as f:
		listed = dict((line.split()[0], line.split()[1]) for line in f if line.startswith("cgtest"))
	wanted = {"cgtest00": "305", "cgtest01": "326"}
	for name in sorted(wanted):
		t.check(listed.get(name) == wanted[name], "expected-counts lists %s checks for %s" % (wanted[name], name), "it says %s" % listed.get(name))
	names = sorted(wanted)
	make = os.environ.get("MAKE", "make")
	# the environment of this test is not for the tests of that directory
	env = dict((k, v) for (k, v) in os.environ.items() if not k.startswith("RAZOR_TEST_") and k not in ("MAKEFLAGS", "MFLAGS", "MAKELEVEL"))
	if not t.check(t.logged([make, "-C", d] + names, opt.work, "cgtests-build", env), "make cgtest00 cgtest01 in tests/cgtests"):
		return
	for name in names:
		for suffix in (".log", ".trs"):
			if os.path.exists(os.path.join(d, name + suffix)):
				os.remove(os.path.join(d, name + suffix))
	ok = t.logged([make, "-C", d, "check-TESTS", "TESTS=" + " ".join(names)], opt.work, "cgtests-check", env)
	t.check(ok, "make check-TESTS TESTS=\"cgtest00 cgtest01\"", "log: %s" % os.path.join(opt.work, "cgtests-check.log"))
	for name in names:
		log = os.path.join(d, name + ".log")
		text = ""
		if os.path.exists(log):
			with open(log, "rb") as f:
				text = f.read().decode("latin-1")
		said = re.search(r"\^\^\^ (.*?)\r?\n", text)
		counted = re.search(r"check-count: %s: ok: \"All %s tests passed OK\", exit status 0" % (name, wanted[name]), text)
		t.check(counted is not None and "PASS %s" % name in text, name, said.group(1) if said else "no result line in %s" % log)
#}}}
#{{{  def step_more ()
def step_more():
	d = t.fresh("more")
	for name in ("deadlock", "deadnokbd", "stop", "delay", "altkey", "nokbd"):
		shutil.copy(os.path.join(t.HERE, "light", name + ".occ"), d)
		if not t.razor(d, name, name + ".occ"):
			t.check(False, name, "does not build: see %s" % os.path.join(d, "build-" + name + ".log"))
			return
	for host in t.hosts():
		how = host.name
		t.expect_run("%s: a deadlock is reported, status 2 (the keyboard is not what it waits for)" % how,
			t.run(host.command("deadlock"), d, host.env, name="deadlock-" + host.tag), status=2, out=b"a\n", err=t.DEADLOCK)
		t.expect_run("%s: the same in a program without a keyboard channel" % how,
			t.run(host.command("deadnokbd"), d, host.env, name="deadnokbd-" + host.tag), status=2, out=b"a\n", err=t.DEADLOCK)
		t.expect_run("%s: STOP ends the program with status 1" % how,
			t.run(host.command("stop"), d, host.env, name="stop-" + host.tag), status=1, out=b"a\n", err=t.STOPPED)
		r = t.run(host.command("deadlock"), d, host.env, name="deadlock-idle-" + host.tag, stdin=t.idle(3.0), limit=13)
		if t.check(r.alone, "%s: ... also while the keyboard process waits (standard input open, silent)" % how,
				"ended by itself" if r.alone else "still running after 3 s"):
			t.expect_run("%s: ... with the same report" % how, r, status=2, out=b"a\n", err=t.DEADLOCK)
		# what the program leaves on standard input is there for the next command
		line = " ".join(shlex.quote(a) for a in host.command("nokbd")) + "; cat"
		t.expect_run("%s: a program without a keyboard channel leaves standard input alone" % how,
			t.run(["/bin/sh", "-c", line], d, host.env, name="nokbd-" + host.tag, stdin=b"abc"), out=b"a\nabc")
		r = t.run(host.command("delay"), d, host.env, name="delay-" + host.tag)
		if t.expect_run("%s: a timer wait of 0.3 s" % how, r, out=b"a\nb\n"):
			t.check(r.wall >= 0.3, "%s: ... and it took that long" % how, "%.2f s" % r.wall)
		# a dot every 100 ms, and every key at once; q ends it
		r = t.run(host.command("altkey"), d, host.env, name="altkey-" + host.tag, stdin=t.Typed([(1.2, b"x", None), (0.5, b"q", None)]))
		text = r.out.decode("latin-1")
		ok = r.status == 0 and r.err == b"" and re.match(r"^\.{2,14}x\.{3,7}q$", text) is not None
		t.check(ok, "%s: keyboard and timer in one ALT (x after 1.2 s, q 0.5 s later)" % how,
			"status %s, stdout %s, stderr %s" % (r.status, t.show(r.out), t.show(r.err)))
	t.skipped_hosts("deadlock, STOP, a timer, keyboard and timer in one ALT")
	env = t.launcher_env()
	# PROCs that are second names of other PROCs (the compiler gives them
	# no code, only a jump to the entry of the other one)
	for f in ("renlib.occ", "renmain.occ", "number.occ"):
		shutil.copy(os.path.join(t.HERE, "light", f), d)
	if t.check(t.occbuild(d, "renlib.occ", mode="--object") and t.occbuild(d, "renmain.occ", objects=["renlib.o"]),
			"build renlib.occ (an object) and renmain.occ, which uses it"):
		t.expect_run("launcher: second names of PROCs of the same and of another module, called from a third",
			t.run(["./renmain"], d, env, name="renmain"), out=b"abab\ncdcd\nef\neoeoe\n")
	if t.check(t.occbuild(d, "number.occ"), "build number.occ"):
		t.expect_run("launcher: out.number of the course library (a second name of out.int)",
			t.run(["./number"], d, env, name="number"), out=b"42\n")
	# ... and programs whose top-level PROC is itself only a second name
	for f in ("rm1.occ", "rm2.occ", "rmlib.occ"):
		shutil.copy(os.path.join(t.HERE, "light", f), d)
	if t.check(t.occbuild(d, "rm1.occ"), "build rm1.occ"):
		t.expect_run("launcher: the top-level PROC is a second name of a PROC of the same module",
			t.run(["./rm1"], d, env, name="rm1"), out=b"real main\n  7\n")
	if t.check(t.occbuild(d, "rmlib.occ", mode="--object") and t.occbuild(d, "rm2.occ", objects=["rmlib.o"]),
			"build rmlib.occ (an object) and rm2.occ, which uses it"):
		t.expect_run("launcher: the top-level PROC is a second name of a PROC of another module",
			t.run(["./rm2"], d, env, name="rm2", stdin=b"k"), out=b"library main\nk\n")
#}}}

STEPS = [("skip", step_skip), ("hello", step_hello), ("trivial", step_trivial), ("module", step_module),
	("commstime", step_commstime), ("echo", step_echo), ("cgtests", step_cgtests), ("more", step_more)]

if __name__ == "__main__":
	wanted = t.begin("light")
	for a in wanted:
		if a not in [s for (s, f) in STEPS]:
			sys.exit("light.py: do not know %s (see the head of the script)" % a)
	for (name, function) in STEPS:
		if not wanted or name in wanted:
			function()
	sys.exit(t.end())
