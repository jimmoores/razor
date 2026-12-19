#!/usr/bin/env python3
#
#	sched.py -- scheduling in programs of the wasm32 target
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
#	usage: sched.py [OPTION...] [STEP...]     (options: see wasmtest.py)
#
#	Steps (all of them when none is named):
#	  order    sched/order.occ: who runs after a pause, which guard a
#	           PRI ALT and an ALT take, priorities, PRI PAR, how evenly
#	           processes that pause share the processor
#	  loop     sched/loop.occ: a loop that computes keeps the processor
#	           from a process with a timer; with the driver's -P it does
#	           not
#	  busy     sched/busy.occ, three seconds of computing: the host still
#	           gets its turn (a signal ends the program at once, and a
#	           page never keeps the browser for long: the longest time
#	           is measured)
#	  mobiles  sched/mobiles.occ: mobile data, channel ends and a mobile
#	           process move between processes
#
#	What order.occ, loop.occ and mobiles.occ print is what they print
#	when built natively and run with one scheduler thread
#	(CCSP_RUNTIME_THREADS=1): this target has one.
#
import signal
import sys

import wasmtest as t

ORDER = [
	"three processes that pause: ABCABCABC",
	"PRI ALT a first, PRI ALT b first, ALT: aaaa bbbb bbaa",
	"PRI ALT with SKIP, then with a timer: sctc",
	"an urgent process (h) and one that is not (l), both ready: hhhlll",
	"the urgent process is sent a message between 1 and 2: 1h2",
	"a timer of 20 ms beside 60 ms of computing with pauses: hl",
	"a timer of 20 ms beside 60 ms of computing without: lh",
	"PRI PAR of p and q, which pause: pqpqpq",
	"four processes that count and pause for 300 ms: within 1% of each other",
]
MOBILES = [
	"a mobile array, there and back: 1000 elements, the last is 1998",
	"a server end that moves after two answers: 10 20 300 400",
	"a client end shared by three: the server was asked for 6",
	"five forked servers, each with an end of its own: 105",
	"a mobile process that counts, here and where it was sent: 1 2 3 4",
]
# A page must not keep the browser's main thread longer than this at a
# time (the host gives a program 10 ms before it lets the browser do
# other work).
LONGEST_MS = 100

# Runs in the page before its own scripts: measures, while the program
# runs, the longest time between two turns of a task that asks for the
# next turn at once.
PROBE = """(() => {
	let last = performance.now(), longest = 0, turns = 0;
	const channel = new MessageChannel();
	channel.port1.onmessage = () => {
		const now = performance.now();
		const root = document.documentElement;
		if (root && root.dataset.razorState === 'running') {
			longest = Math.max(longest, now - last);
			turns++;
		}
		last = now;
		channel.port2.postMessage(0);
	};
	channel.port2.postMessage(0);
	window.razorTestProbe = () => ({ longest, turns });
})()"""


def text(lines):
	return ("\n".join(lines) + "\n").encode()


def everywhere(what, directory, name, lines):
	"""the program NAME prints LINES in every host"""
	for host in t.hosts():
		t.expect_run("%s: %s" % (host.name, what), t.run(host.command(name), directory, host.env, name=host.tag), out=text(lines))
	t.skipped_hosts(what)
	found = t.pages(directory, [name + ".html"], limit=30)
	if found is None:
		t.skip("page: " + what, "no Chrome")
	else:
		t.check(t.page_ended(found[0]) and t.page_lines(found[0]) == lines, "page: " + what, t.page_says(found[0]))


#{{{  def step_order ()
def step_order():
	d = t.program("sched", "order.occ", html=True, c=["marks.c"])
	if d is not None:
		everywhere("the order in which processes run", d, "order", ORDER)
#}}}
#{{{  def step_loop ()
def step_loop():
	for (opts, where, trace, what) in (((), "loop", b"lttt\n", "a loop that computes keeps the processor: the three ticks come after it"),
			(("-P",), "loop-pauses", b"tttl\n", "built with -P the loop pauses at its end: the ticks come while it runs")):
		d = t.program("sched", "loop.occ", where=t.fresh(where), opts=opts, c=["marks.c"])
		if d is None:
			continue
		for host in t.hosts():
			t.expect_run("%s: %s" % (host.name, what), t.run(host.command("loop"), d, host.env, name=host.tag), out=trace)
	t.skipped_hosts("a loop that computes, with and without -P")
#}}}
#{{{  def step_busy ()
def step_busy():
	d = t.program("sched", "busy.occ", html=True)
	if d is None:
		return
	for host in t.hosts():
		r = t.run(host.command("busy"), d, host.env, name=host.tag)
		if t.expect_run("%s: three seconds of computing" % host.name, r, out=b"busy\ndone\n"):
			t.check(r.wall >= 3.0, "%s: ... take three seconds" % host.name, "%.2f s, %.2f s of processor time" % (r.wall, r.cpu))
	t.skipped_hosts("three seconds of computing")
	# the launcher's host must get its turn to see a signal
	r = t.run(["./busy"], d, t.launcher_env(), name="launcher-term", sig=(1.0, signal.SIGTERM))
	ok = r.status == 0 and r.out == b"busy\n" and r.after is not None and r.after < 1.0
	t.check(ok, "launcher: SIGTERM ends a program that computes, at once and with status 0",
		"status %s, stdout %s, %s" % (r.status, t.show(r.out), "no end" if r.after is None else "%.2f s after the signal" % r.after))
	# and a page must let the browser work
	found = t.pages(d, ["busy.html"], limit=30, before=PROBE,
		steps=[{"wait": "document.documentElement.dataset.razorState === 'exited'"}, {"eval": "window.razorTestProbe()"}])
	if found is None:
		t.skip("page: three seconds of computing", "no Chrome")
		return
	p = found[0]
	t.check(t.page_ended(p) and t.page_lines(p) == ["busy", "done"], "page: three seconds of computing", t.page_says(p))
	probe = (p.get("values") or [None])[0]
	if not isinstance(probe, dict):
		t.check(False, "page: ... never keep the browser for long", "nothing was measured: %s" % t.page_says(p))
		return
	# a hundred turns a second is what slices of 10 ms give
	ok = probe["turns"] > 100 and probe["longest"] < LONGEST_MS
	t.check(ok, "page: ... never keep the browser for long (the limit here is %d ms)" % LONGEST_MS,
		"the longest time between two turns of another task was %.1f ms; it had %d turns" % (probe["longest"], probe["turns"]))
#}}}
#{{{  def step_mobiles ()
def step_mobiles():
	d = t.program("sched", "mobiles.occ", html=True)
	if d is not None:
		everywhere("mobile data, channel ends and a mobile process on the move", d, "mobiles", MOBILES)
#}}}

STEPS = [("order", step_order), ("loop", step_loop), ("busy", step_busy), ("mobiles", step_mobiles)]

if __name__ == "__main__":
	wanted = t.begin("sched")
	for a in wanted:
		if a not in [s for (s, f) in STEPS]:
			sys.exit("sched.py: do not know %s (see the head of the script)" % a)
	for (name, function) in STEPS:
		if not wanted or name in wanted:
			function()
	sys.exit(t.end())
