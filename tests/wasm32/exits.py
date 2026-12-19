#!/usr/bin/env python3
#
#	exits.py -- the ways a program of the wasm32 target can end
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
#	usage: exits.py [OPTION...] [PROGRAM...]     (options: see wasmtest.py)
#
#	Every program of exits/ ends in a way of its own: it runs to its end,
#	stops with an error, deadlocks, runs out of memory, faults in C code,
#	or is left waiting.  Each is built in HALT and in STOP mode and run
#	under the launcher, as a WASI command (node:wasi, wasmtime) and as a
#	packed page.  Checked: the exit status, standard output and standard
#	error byte for byte (the terminal of the page: that it shows both),
#	and that the program does end without having used the processor for
#	long.  The programs nfw*.occ are built with --octran-opts=--nfw: their
#	top-level process does not wait for the processes it FORKs, and the
#	program ends with it.  The expected statuses and messages are those of
#	a native program, except where this target has none to copy:
#
#	  70    the run-time system gave up (no memory, a wait that nothing
#	        can end): elsewhere exit (-8) or a segmentation fault
#	  134   the Razor host's status for a module that trapped
#
import re
import sys

import wasmtest as t

FSTOPPED = b"KRoC: application error, stopped. (BSeterr)\n"
RANGE = rb"KRoC: range error at address 0x[0-9a-f]+\.\n"
NOMEM = rb"KRoC: fatal: out of memory \(\d+ bytes requested\)\n"
# a blocking call waits for an event that standard input cannot bring
WAITS_HOST = b"razor: fatal: the program waits for an event that cannot happen any more\n"
WAITS_WASI = b"KRoC: fatal: the program waits for an event that only the Razor host can signal\n"


def matches(pattern):
	return lambda data: re.fullmatch(pattern, data, re.S) is not None


def error(out, err=t.STOPPED):
	"""a run-time error: the program is stopped in HALT mode; in STOP mode
	only the process is, and what is left of the program deadlocks"""
	return {"halt": (1, out, err), "stop": (2, out, t.DEADLOCK)}


def same(status, out, err=b""):
	return {"halt": (status, out, err), "stop": (status, out, err)}


def trap(message):
	"""a fault in C code: the Razor host says what the engine said and ends
	with 134; a WASI runtime reports it in its own way"""
	err = None if message is None else b"razor: fatal: " + message + b"\n"
	return {"halt": (t.HOST_TRAP, b"before\n", err), "stop": (t.HOST_TRAP, b"before\n", err), "trap": True}


C = {"c": ["exits.c"]}
# the top-level process does not wait for the processes it FORKs; what
# they would print later is not on the terminal of the page either
NFW = {"opts": ["--octran-opts=--nfw"], "exact": True}

PROGRAMS = [
	("normal", same(0, b"before\nend\n", b"on err\n"), {}),
	("causeerror", error(b"before\n"), {}),
	("stop", error(b"before\n"), {}),
	("overflow", error(b"before\n"), {}),
	("divzero", error(b"before\n"), {}),
	("realdiv", error(b"before\n", FSTOPPED), {}),
	("realovf", error(b"before\n", FSTOPPED), {}),
	("range", {"halt": (1, b"before\n", matches(RANGE + re.escape(b"KRoC: application error, stopped. (BasicRangeError)\n"))),
		"stop": (2, b"before\n", matches(RANGE + re.escape(t.DEADLOCK)))}, {}),
	("shift", {"halt": (1, b"before\n", matches(RANGE + re.escape(b"KRoC: application error, stopped. (BasicRangeError)\n"))),
		"stop": (2, b"before\n", matches(RANGE + re.escape(t.DEADLOCK)))}, {}),
	("deadlock", same(2, b"before\n", t.DEADLOCK), {}),
	("deadnokbd", same(2, b"before\n", t.DEADLOCK), {}),
	("deadtimer", same(2, b"before\ntick\n", t.DEADLOCK), {"least": 0.4}),
	("errpar", {"halt": (1, b"before\n", t.STOPPED), "stop": (2, b"before\ntick\ntick\ntick\n", t.DEADLOCK)}, {}),
	("forkend", same(0, b"b\ne\n1\n3\n"), {"least": 0.3}),
	("forkblocked", same(2, b"b\ne\ns\n", t.DEADLOCK), {}),
	("forkerr", error(b"b\ne\n2\n"), {}),
	# what the FORKed process would print after a timeout never comes: also
	# not with standard input open, which the keyboard process waits for
	("nfwtick", same(0, b"main ends\n"), dict(NFW, open=True)),
	("nfwlater", same(0, b"main ends\n"), NFW),
	("queued", same(0, b"line\npartial", b"err line\nerr partial"), {}),
	("spnormal", same(0, b"before\nend without newline"), {}),
	("spstop", error(b"before\npartial"), {}),
	("soexit", same(0, b"before\nno newline"), {}),
	("soexitpar", same(0, b"before\n"), {}),
	("oom", same(t.BAD_EXIT, matches(rb"before\n\.+"), matches(NOMEM)), {}),
	("oombig", same(t.BAD_EXIT, b"before\n", matches(NOMEM)), {}),
	# (it recurses until memory runs out, which is all processor time: about
	# a minute of it on an Apple M-series machine under node 25)
	("deeprec", same(t.BAD_EXIT, b"before\n", matches(NOMEM)), {"limit": 240, "cpu": 180}),
	("bigvs", same(0, b"before\nafter\n"), {}),
	("ctrap0", trap(b"unreachable"), C),
	("ctrap1", trap(b"unreachable"), C),
	("ctrap2", trap(b"memory access out of bounds"), C),
	# what the engine calls it differs from one engine to the next
	("ctrap3", trap(None), C),
	("ctrap4", trap(b"divide by zero"), C),
	("ctrap5", trap(b"memory access out of bounds"), C),
	("cexit", same(5, b"before\nC exit 5\n"), C),
	("parkend", {"halt": (None, b"before\nother\n", b""), "stop": (None, b"before\nother\n", b""), "parked": True}, C),
	("parkdead", {"halt": (None, b"before\n", b""), "stop": (None, b"before\n", b""), "parked": True}, C),
	("parkstop", {"halt": (1, b"before\nstop\n", t.STOPPED), "stop": (None, b"before\nstop\n", b""), "parked": True}, C),
]


#{{{  def command_line (name, mode, d, expected, more)
def command_line(name, mode, d, expected, more):
	(status, out, err) = expected[mode]
	for host in t.hosts():
		what = "%s (%s), %s" % (name, mode.upper(), host.name)
		if status is None:
			# left waiting for an event: while standard input may still
			# bring something the program waits, and uses no processor
			r = t.run(host.command(name), d, host.env, name="%s-idle" % host.tag, stdin=t.idle(2.0), limit=12)
			wrong = []
			if r.alone:
				wrong.append("it ended by itself (status %s) while standard input was open" % r.status)
			if r.cpu > 1.0:
				wrong.append("it used %.2f s of processor time in 2 s of waiting" % r.cpu)
			t.check(not wrong, what + ": waits while standard input is open", "; ".join(wrong) or "%.2f s of processor time, stdout %s" % (r.cpu, t.show(r.out, 40)))
			# ... and once standard input has ended, nothing can end the
			# wait: the program is ended, and says why
			r = t.run(host.command(name), d, host.env, name="%s-null" % host.tag, limit=20)
			if host.wasi:
				t.expect_run(what + ": at the end of standard input the wait is given up", r, status=t.BAD_EXIT, out=out, err=WAITS_WASI)
			else:
				t.expect_run(what + ": at the end of standard input the wait is given up", r, status=t.HOST_TRAP, out=out, err=WAITS_HOST)
			continue
		r = t.run(host.command(name), d, host.env, name=host.tag, limit=more.get("limit", 20))
		if expected.get("trap") and host.wasi:
			# the runtime's own report of a trap: a status that is not 0,
			# and its own words
			ok = r.status not in (0, None) and r.out == out and len(r.err) > 0
			t.check(ok, what + ": a trap, reported by the runtime", "status %s, stdout %s, stderr %s" % (
				"TIME LIMIT" if r.status is None else r.status, t.show(r.out, 40), t.show(r.err, 60)))
		elif expected.get("trap") and err is None:
			t.expect_run(what, r, status=status, out=out, err=lambda e: e.startswith(b"razor: fatal: "))
		else:
			t.expect_run(what, r, status=status, out=out, err=err)
		if r.wall < more.get("least", 0):
			t.check(False, what + ": it takes its time", "%.2f s, expected at least %.2f s" % (r.wall, more["least"]))
		if r.cpu > more.get("cpu", 5):
			t.check(False, what + ": it does not spin", "%.2f s of processor time" % r.cpu)
		if more.get("open"):
			# the same with standard input open and silent: the program
			# ends all the same, it does not wait for input
			o = t.run(host.command(name), d, host.env, name="%s-open" % host.tag, stdin=t.idle(5.0), limit=more.get("limit", 20))
			t.expect_run(what + ", standard input open", o, status=status, out=out, err=err)
			t.check(o.alone, what + ", standard input open: it ends by itself",
				"%.2f s" % o.wall if o.alone else "it was still running when standard input was closed after 5 s")
	t.skipped_hosts("%s (%s)" % (name, mode.upper()))
#}}}
#{{{  def in_pages (built)
def text_of(data):
	return data.decode("latin-1").strip() if isinstance(data, bytes) else None


def in_order(text, wanted):
	"""whether TEXT has every line of WANTED, one after the other"""
	at = 0
	for line in wanted.split("\n"):
		found = text.find(line, at)
		if found < 0:
			return False
		at = found + len(line)
	return True


def in_pages(built):
	ending = [b for b in built if b[3][b[1]][0] is not None]
	waiting = [b for b in built if b[3][b[1]][0] is None]
	for (group, limit) in ((ending, 60), (waiting, 3)):
		by_dir = {}
		for b in group:
			by_dir.setdefault(b[2], []).append(b)
		for (d, some) in by_dir.items():
			found = t.pages(d, [name + ".html" for (name, mode, d, expected, more) in some], limit=limit)
			if found is None:
				for (name, mode, d, expected, more) in some:
					t.skip("%s (%s), page" % (name, mode.upper()), "no Chrome")
				continue
			for ((name, mode, d, expected, more), p) in zip(some, found):
				(status, out, err) = expected[mode]
				what = "%s (%s), page" % (name, mode.upper())
				text = p.get("text") or ""
				wrong = []
				if p.get("error"):
					wrong.append(p["error"])
				if status is None:
					if p.get("state") != "running":
						wrong.append("state %s (status %s), expected: still running" % (p.get("state"), p.get("status")))
				else:
					state = "failed" if status == t.HOST_TRAP else "exited"
					if p.get("state") != state or p.get("status") != status:
						wrong.append("state %s, status %s, expected %s, %s" % (p.get("state"), p.get("status"), state, status))
					line = "failed (status %d)" % status if state == "failed" else "exited with status %d" % status
					if p.get("line") != line:
						wrong.append("the status line says %r, expected %r" % (p.get("line"), line))
				# the terminal has both streams, one among the other: the
				# lines of each must be there, in their order
				for part in (out, err):
					wanted = text_of(part)
					if wanted is not None and not in_order(text, wanted):
						wrong.append("the terminal shows %r, without the lines of %r" % (text, wanted))
				if more.get("exact") and text.strip() != text_of(out):
					wrong.append("the terminal shows %r, expected only %r" % (text, text_of(out)))
				if status is not None and status != t.HOST_TRAP and p.get("errors"):
					wrong.append("errors of the page: %s" % p["errors"])
				t.check(not wrong, what, "; ".join(wrong) or "state %s, status %s, %r" % (p.get("state"), p.get("status"), text[-60:]))
#}}}

if __name__ == "__main__":
	wanted = t.begin("exits")
	names = [p[0] for p in PROGRAMS]
	for a in wanted:
		if a not in names:
			sys.exit("exits.py: no program %s (there are: %s)" % (a, " ".join(names)))
	built = []
	for (name, expected, more) in PROGRAMS:
		if wanted and name not in wanted:
			continue
		for mode in ("halt", "stop"):
			d = t.program("exits", name + ".occ", html=True, stop=(mode == "stop"), opts=more.get("opts", ()),
				c=more.get("c", ()), also=["say.inc"])
			if d is None:
				continue
			built.append((name, mode, d, expected, more))
			command_line(name, mode, d, expected, more)
	in_pages(built)
	sys.exit(t.end())
