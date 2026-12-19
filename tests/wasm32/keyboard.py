#!/usr/bin/env python3
#
#	keyboard.py -- keyboard and screen of programs of the wasm32 target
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
#	usage: keyboard.py [OPTION...] [STEP...]     (options: see wasmtest.py)
#
#	Steps (all of them when none is named):
#	  pipe      standard input is a pipe: the end of the input (the keyboard
#	            channel gives 255 then, and again whenever it is read, as
#	            natively), 200000 bytes at once and in pieces, line input
#	            of the host i/o library
#	  output    a megabyte of output: to a file, and into a pipe whose
#	            reader is slow; a reader that goes away
#	  terminal  under the launcher on a pseudo-terminal: the terminal is
#	            put into raw mode only for a program that has a keyboard
#	            channel, and is as it was after every kind of end: the
#	            program's own, an error, a deadlock, a signal.  Under a
#	            plain WASI host it stays in line mode.
#	  shared    standard input that the next command reads as well: a
#	            program without a keyboard channel leaves all of it, one
#	            that reads keys from a file takes those and one more
#	  page      in a browser: what the course library writes to move the
#	            cursor, to erase and to colour; a large paste; a megabyte
#	            of output (the page keeps a bounded number of lines)
#
import hashlib
import os
import shlex
import shutil
import signal
import sys

import wasmtest as t

COOKED = {"echo": True, "canonical": True}
RAW = {"echo": False, "canonical": False}


def mega():
	"""what mega.occ writes"""
	lines = []
	for i in range(16384):
		lines.append(("%5d" % i).encode() + bytes(ord("a") + (i + j) % 26 for j in range(58)) + b"\n")
	return b"".join(lines)


def digest(data):
	return hashlib.sha1(data).hexdigest()[:12]


#{{{  def step_pipe ()
def step_pipe():
	d = t.fresh("pipe")
	built = [t.program("keyboard", f, where=d) is not None for f in ("echo6.occ", "count.occ", "lines.occ")]
	if not all(built):
		return
	block = (b"0123456789abcdef" * 12500)[:200000]
	counted = ("n=%d sum=%d\n" % (len(block), sum(block))).encode()
	pieces = [(0.05, block[i:i + 20000], None) for i in range(0, len(block), 20000)] + [(0.05, b"$", None)]
	for host in t.hosts():
		how = host.name
		t.expect_run("%s: at the end of the input, and after it, the keyboard channel gives 255" % how,
			t.run(host.command("echo6"), d, host.env, name="echo6-" + host.tag, stdin=b"ab"), out=b"ab####\n")
		t.expect_run("%s: 200000 bytes written to the pipe at once all arrive" % how,
			t.run(host.command("count"), d, host.env, name="count1-" + host.tag, stdin=block + b"$", limit=60), out=counted)
		t.expect_run("%s: ... and written in ten pieces" % how,
			t.run(host.command("count"), d, host.env, name="count2-" + host.tag, stdin=t.Typed(pieces), limit=60), out=counted)
		# so.gets: lines, an empty line, and "operation failed" at the end
		t.expect_run("%s: line input of the host i/o library, to the end of the input" % how,
			t.run(host.command("lines"), d, host.env, name="lines-" + host.tag, stdin=b"one\ntwo words\n\nlast\n"),
			out=b"3 [one]\n9 [two words]\n0 []\n4 [last]\nend, result 128\n")
	t.skipped_hosts("keyboard through a pipe")
#}}}
#{{{  def step_output ()
def step_output():
	d = t.program("keyboard", "mega.occ", html=True)
	if d is None:
		return
	wanted = mega()
	for host in t.hosts():
		how = host.name
		r = t.run(host.command("mega"), d, host.env, name="mega-" + host.tag, limit=120)
		t.check(r.status == 0 and r.out == wanted and r.err == b"", "%s: a megabyte of output" % how,
			"status %s, %d bytes (digest %s, expected %d bytes, %s), stderr %s, %.1f s" % (
				r.status, len(r.out), digest(r.out), len(wanted), digest(wanted), t.show(r.err, 60), r.wall))
		# a reader that starts late and reads slowly: the pipe is full most of the time
		reader = "import sys, time\ntime.sleep(1)\nn = 0\nwhile True:\n\tb = sys.stdin.buffer.read(32768)\n\tif not b:\n\t\tbreak\n\tn += 1\n\tsys.stdout.buffer.write(b)\n\tif n % 4 == 0:\n\t\ttime.sleep(0.01)\n"
		with open(os.path.join(d, "slow.py"), "w") as f:
			f.write(reader)
		line = " ".join(shlex.quote(a) for a in host.command("mega")) + " | " + shlex.quote(sys.executable) + " slow.py"
		r = t.run(["/bin/sh", "-c", line], d, host.env, name="slow-" + host.tag, limit=120)
		t.check(r.status == 0 and r.out == wanted, "%s: ... into a pipe whose reader is slow" % how,
			"status %s, %d bytes (digest %s), stderr %s, %.1f s" % (r.status, len(r.out), digest(r.out), t.show(r.err, 60), r.wall))
	t.skipped_hosts("a megabyte of output")
	# The reader goes away while the program prints: a native program
	# gets SIGPIPE then and ends tidily with status 0; so must this one,
	# whether it writes to the screen channel or with the host i/o library.
	gone = [("pages", "forever", "the screen channel"), ("keyboard", "spforever", "the host i/o library")]
	if all(t.program(group, name + ".occ", where=d) is not None for (group, name, what) in gone):
		for host in t.hosts():
			for (group, name, what) in gone:
				status = os.path.join(d, "gone.status")
				if os.path.exists(status):
					os.unlink(status)
				line = "( " + " ".join(shlex.quote(a) for a in host.command(name)) + "; echo $? > gone.status ) | head -2"
				r = t.run(["/bin/sh", "-c", line], d, host.env, name="gone-%s-%s" % (name, host.tag), limit=20)
				said = open(status).read().strip() if os.path.exists(status) else "none (it did not end)"
				lines = b"".join(b"line %d of a program that never stops printing\n" % n for n in range(2))
				t.check(said == "0" and r.out == lines and r.err == b"", "%s: the reader of the output goes away (%s): the program ends, status 0" % (host.name, what),
					"status %s, stdout %s, stderr %s, %.1f s" % (said, t.show(r.out, 40), t.show(r.err, 60), r.wall))
		t.skipped_hosts("a reader that goes away")
	found = t.pages(d, ["mega.html"], limit=120)
	if found is None:
		t.skip("page: a megabyte of output", "no Chrome")
		return
	p = found[0]
	text = p.get("text") or ""
	last = wanted.decode().rstrip("\n").split("\n")[-20:]
	shown = text.rstrip("\n").split("\n")
	ok = p.get("state") == "exited" and p.get("status") == 0 and shown[-20:] == last and not p.get("errors")
	# the page keeps the screen and a bounded number of lines that scrolled off
	bounded = len(shown) < 16384
	t.check(ok, "page: a megabyte of output ends, and the last lines are on the terminal",
		"state %s, status %s, %d lines kept, last line %r, %.1f s %s" % (p.get("state"), p.get("status"), len(shown), shown[-1] if shown else "", p.get("seconds", 0), p.get("why") or p.get("error") or ""))
	t.check(bounded, "page: ... and the terminal keeps a bounded number of the 16384 lines", "%d lines" % len(shown))
#}}}
#{{{  def step_terminal ()
def step_terminal():
	d = t.fresh("terminal")
	shutil.copy(os.path.join(t.HERE, "exits", "exits.c"), d)
	obj = t.cc(d, "exits.c")
	if not t.check(obj is not None, "compile exits.c"):
		return
	shutil.copy(os.path.join(t.HERE, "keyboard", "keystop.occ"), d)
	if not t.check(t.occbuild(d, "keystop.occ", objects=[obj]), "build keystop.occ") or t.program("keyboard", "quiet.occ", where=d) is None:
		return
	env = t.launcher_env()

	def modes(result, during):
		wrong = []
		if result.get("error"):
			wrong.append(str(result["error"]))
		got = result.get("modes", {})
		for (name, want) in (("during", during), ("end", COOKED)):
			m = got.get(name)
			if m is None or any(m.get(k) != v for (k, v) in want.items()):
				wrong.append("mode %s is %s, expected %s" % (name, m, want))
		return wrong

	# a program without a keyboard channel leaves the terminal alone
	r = t.pty(["./quiet"], [{"expect": "a"}, {"sleep": 300}, {"mode": "during"}, {"expect": "b"}], d, env, name="quiet")
	wrong = modes(r, COOKED)
	if r.get("status") != 0:
		wrong.append("status %s" % r.get("status"))
	t.check(not wrong, "terminal: a program without a keyboard channel leaves the terminal in line mode", "; ".join(wrong) or "echo and line mode stay on")
	# ... and the interrupt key ends it, tidily and with status 0, as it ends a native program
	r = t.pty(["./quiet"], [{"expect": "a"}, {"sleep": 300}, {"mode": "during"}, {"send": "\x03"}], d, env, name="quiet-interrupt")
	wrong = modes(r, COOKED)
	if r.get("status") != 0:
		wrong.append("status %s" % r.get("status"))
	if "b" in r.get("output", ""):
		wrong.append("output %r: it went on" % r.get("output", ""))
	t.check(not wrong, "terminal: the interrupt key ends a program without a keyboard channel with status 0", "; ".join(wrong) or "output %r" % r.get("output", ""))

	# a program with one gets every key at once, without echo; and the
	# terminal is as it was however the program ends
	raw = [{"waitmode": RAW}, {"mode": "during"}, {"send": "x"}, {"expect": "x"}]
	ends = [
		("the program ends", [{"send": "q"}, {"expect": "q"}], 0, "xq"),
		("an error (STOP)", [{"send": "s"}, {"expect": "stopped"}], 1, "KRoC: application error, stopped. (BNSeterr)"),
		("a deadlock", [{"send": "d"}, {"expect": "deadlocked"}], 2, "KRoC: program deadlocked (no processes to run)"),
		("no memory", [{"send": "m"}, {"expect": "out of memory"}], t.BAD_EXIT, "KRoC: fatal: out of memory"),
		("a trap in C code", [{"send": "t"}, {"expect": "razor: fatal"}], t.HOST_TRAP, "razor: fatal: unreachable"),
		# a signal ends the program with status 0, as it ends a native one
		("the interrupt key (Control-C)", [{"send": "\x03"}], 0, None),
		("the quit key (Control-\\)", [{"send": "\x1c"}], 0, None),
		("SIGINT", [{"signal": "INT"}], 0, None),
		("SIGTERM", [{"signal": "TERM"}], 0, None),
		("SIGHUP", [{"signal": "HUP"}], 0, None),
		("SIGQUIT", [{"signal": "QUIT"}], 0, None),
	]
	for (what, steps, status, text) in ends:
		r = t.pty(["./keystop"], raw + steps, d, env, name="keystop")
		wrong = modes(r, RAW)
		if r.get("status") != status:
			wrong.append("status %s, expected %s" % (r.get("status"), status))
		if text is not None and text not in r.get("output", ""):
			wrong.append("output %r, without %r" % (r.get("output", "")[-200:], text))
		t.check(not wrong, "terminal: raw mode while a program with a keyboard channel runs; as before after: %s" % what,
			"; ".join(wrong) or "status %s" % r.get("status"))
	# stopped from the keyboard and continued: line mode while it is stopped
	r = t.pty(["./keystop"], raw + [{"send": "\x1a"}, {"stopped": True}, {"mode": "stopped"},
		{"signal": "CONT"}, {"waitmode": RAW}, {"send": "y"}, {"expect": "y"}, {"send": "q"}, {"expect": "q"}], d, env, name="suspend")
	wrong = modes(r, RAW)
	m = r.get("modes", {}).get("stopped")
	if m is None or not m.get("echo") or not m.get("canonical"):
		wrong.append("mode while stopped is %s, expected line mode" % m)
	if r.get("status") != 0:
		wrong.append("status %s, expected 0" % r.get("status"))
	t.check(not wrong, "terminal: line mode while the program is stopped (Control-Z), raw again when it continues", "; ".join(wrong) or "ended with status 0")

	# A plain WASI host leaves the terminal alone: line mode, the terminal
	# echoes what is typed and the program gets it a line at a time ("xq",
	# then the program's own "xq"); the interrupt key ends the host itself
	# with its signal.
	for host in t.hosts():
		if not host.wasi:
			continue
		r = t.pty(host.command("keystop"), [{"sleep": 700}, {"mode": "during"}, {"send": "x"}, {"sleep": 400}, {"mode": "typed"},
			{"send": "q\n"}, {"expect": "xq\r\nxq"}], d, name="line-" + host.tag)
		wrong = [str(r["error"])] if r.get("error") else []
		for name in ("during", "typed", "end"):
			m = r.get("modes", {}).get(name)
			if m is None or any(m.get(k) != v for (k, v) in COOKED.items()):
				wrong.append("mode %s is %s, expected line mode" % (name, m))
		if r.get("status") != 0:
			wrong.append("status %s, expected 0" % r.get("status"))
		t.check(not wrong, "terminal, %s: line mode all the time, keys arrive with the end of the line" % host.name,
			"; ".join(wrong) or "output %r" % r.get("output", ""))
		r = t.pty(host.command("keystop"), [{"sleep": 700}, {"send": "\x03"}], d, name="interrupt-" + host.tag)
		t.check(not r.get("error") and r.get("status") == -signal.SIGINT, "terminal, %s: the interrupt key ends the host with SIGINT" % host.name,
			"status %s %s" % (r.get("status"), r.get("error") or ""))
	t.skipped_hosts("the terminal under a plain WASI host")
#}}}
#{{{  def step_shared ()
def step_shared():
	d = t.fresh("shared")
	built = [t.program("keyboard", f, where=d) is not None for f in ("quiet.occ", "echo6.occ")]
	if not all(built):
		return
	text = b"abcdefghijkl\nsecond line\n"
	with open(os.path.join(d, "in.txt"), "wb") as f:
		f.write(text)
	for host in t.hosts():
		quiet = " ".join(shlex.quote(a) for a in host.command("quiet"))
		echo6 = " ".join(shlex.quote(a) for a in host.command("echo6"))
		# a program without a keyboard channel does not touch standard input
		for (what, line) in (("a file", "( %s; cat ) < in.txt" % quiet), ("a pipe", "cat in.txt | ( %s; cat )" % quiet)):
			r = t.run(["/bin/sh", "-c", line], d, host.env, name="left-" + host.tag)
			t.expect_run("%s: a program without a keyboard channel leaves %s on standard input to the next command" % (host.name, what),
				r, out=b"a\nb\n" + text)
		# One that reads six keys from a file takes those and a seventh,
		# which its keyboard process has read ahead; the next command
		# reads on from there.  (A native program takes all of the file,
		# and so does wasmtime before the program has asked for a byte.)
		if host.name != "wasmtime":
			r = t.run(["/bin/sh", "-c", "( %s; cat ) < in.txt" % echo6], d, host.env, name="taken-" + host.tag)
			t.expect_run("%s: six keys read from a file: the program takes seven bytes, the next command reads on" % host.name,
				r, out=b"abcdef\nhijkl\nsecond line\n")
	t.skipped_hosts("standard input shared with the next command")
#}}}
#{{{  def step_page ()
def step_page():
	d = t.fresh("page")
	built = [t.program("keyboard", f, where=d, html=True) is not None for f in ("screen.occ", "count.occ")]
	if not all(built):
		return
	cell = "(() => { const s = window.razor.term.screen; return [s.cell(2, 3), s.cell(6, 3)].map((c) => [c.ch, c.fg]); })()"
	found = t.pages(d, ["screen.html"], steps=[{"waitText": "end"}, {"eval": cell}], name="screen")
	if found is None:
		t.skip("page: the screen sequences of the course library", "no Chrome")
		return
	p = found[0]
	lines = (p.get("text") or "").split("\n")
	wanted = ["012XY56789", "second", "                      42", "  red plain", "", "      moved", "", "end"]
	t.check(p.get("status") == 0 and lines[:8] == wanted and not p.get("errors"),
		"page: cursor movement and erasing as the course library writes them", "status %s, the terminal shows %r %s" % (
			p.get("status"), lines[:9], p.get("why") or p.get("error") or p.get("errors") or ""))
	values = p.get("values") or [None]
	t.check(values[0] == [["r", 1], ["p", None]], "page: ... and colour: red, then the default again", "cells (2,3) and (6,3): %s" % values[0])
	# a paste of 60000 characters
	block = ("0123456789abcdef" * 3750)
	paste = "(() => { const data = new DataTransfer(); data.setData('text/plain', %r + '$'); return document.querySelector('.razor-term-input').dispatchEvent(new ClipboardEvent('paste', { clipboardData: data, bubbles: true, cancelable: true })); })()" % block
	found = t.pages(d, ["count.html"], steps=[{"wait": "document.querySelector('.razor-term-input') !== null && !document.querySelector('.razor-term-input').disabled"}, {"eval": paste}], limit=60, name="paste")
	p = found[0]
	counted = "n=%d sum=%d" % (len(block), sum(block.encode()))
	t.check(p.get("status") == 0 and (p.get("text") or "").strip() == counted, "page: 60000 characters pasted at once all arrive",
		"status %s, the terminal shows %r, expected %r %s" % (p.get("status"), (p.get("text") or "")[-60:], counted, p.get("why") or p.get("error") or ""))
#}}}

STEPS = [("pipe", step_pipe), ("output", step_output), ("terminal", step_terminal), ("shared", step_shared), ("page", step_page)]

if __name__ == "__main__":
	wanted = t.begin("keyboard")
	for a in wanted:
		if a not in [s for (s, f) in STEPS]:
			sys.exit("keyboard.py: do not know %s (see the head of the script)" % a)
	for (name, function) in STEPS:
		if not wanted or name in wanted:
			function()
	sys.exit(t.end())
