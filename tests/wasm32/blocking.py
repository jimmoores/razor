#!/usr/bin/env python3
#
#	blocking.py -- blocking calls and events in programs of the wasm32 target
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
#	usage: blocking.py [OPTION...] [STEP...]     (options: see wasmtest.py)
#
#	Steps (all of them when none is named):
#	  plain    blocking/plain.occ: calls that wait for an event which the
#	           program signals itself, in every host.  What it prints
#	           about one call that waits, about killing a call and about
#	           calls that return at once is what a native program prints
#	           as well.
#	  hosted   blocking/hosted.occ: calls that wait for events of the
#	           host, signalled by the plug-in of the host's tests, with
#	           the launcher and as a page; and what the hosts say that
#	           do not have the function the program imports
#	  mutual   blocking/mutual.occ: calls that are woken only by the
#	           events of other calls (the two ends of a pipe), or by
#	           their own (a call that wants to be called again), in every
#	           host, also with standard input open: nothing from the host
#	           is needed, and the program must not wait for it.  The
#	           program checks what arrived itself; the expected lines are
#	           those of a run in which everything did, in time.
#
import os
import sys

import wasmtest as t

PLAIN = [
	"a call waits while another process counts: ok",
	"a hundred calls and one signal: 100 ended, the other call still waited",
	"killed while it waits: status 0, result -1",
	"  the next call with its channel is made",
	"a call is made",
	"killed after it has ended: status -1",
	"  the next call with its channel is skipped",
	"  the one after that is made",
	"killed twice before it has begun: status -1, then 0",
	"  the next call with its channel is skipped",
	"  the one after that is made",
	"after ordinary calls: the other process has not run",
	"after blocking calls that return at once: the other process has run",
	# once to begin with, three times for nothing, once when the flag is set
	"calls of the function, signalled three times for nothing: 5",
	# each once to begin with and once when the flag is set
	"calls of the function for the hundred calls: 200",
]
MUTUAL = [
	"1000 bytes through a pipe of 16: all there",
	"beside a timeout: 1000 bytes through a pipe of 16: all there",
	"  and before the timeout",
	"a call that wants to be called again has been called 10 times",
]
HOSTED = [
	"parked: ok",
	# once to begin with, five times for nothing, once when its time has come
	"spurious: 7 calls",
	"many: 60 of 60 waited their time, ok",
	"killed while it waits for the host: status 0, result -1, ok",
	"the event of the killed call wakes the next one for nothing: 3 calls",
]


def text(lines):
	return ("\n".join(lines) + "\n").encode()


#{{{  def step_plain ()
def step_plain():
	d = t.program("blocking", "plain.occ", html=True, c=["flags.c"])
	if d is None:
		return
	for host in t.hosts():
		t.expect_run("%s: calls that wait for an event of the program" % host.name,
			t.run(host.command("plain"), d, host.env, name=host.tag), out=text(PLAIN))
	t.skipped_hosts("calls that wait for an event of the program")
	found = t.pages(d, ["plain.html"], limit=30)
	if found is None:
		t.skip("page: calls that wait for an event of the program", "no Chrome")
	else:
		t.check(t.page_ended(found[0]) and t.page_lines(found[0]) == PLAIN, "page: calls that wait for an event of the program", t.page_says(found[0]))
#}}}
#{{{  def step_hosted ()
def step_hosted():
	plugin = os.path.join(t.opt.src, "runtime", "wasmhost", "tests", "razor-plugin-test.js")
	# for the launcher, and for the page when it is packed
	os.environ["RAZOR_WASM_PLUGINS"] = plugin
	try:
		d = t.program("blocking", "hosted.occ", html=True, c=["hostwait.c"])
		if d is None:
			return
		t.expect_run("launcher: calls that wait for events of the host",
			t.run(["./hosted"], d, t.launcher_env(), name="launcher"), out=text(HOSTED))
		found = t.pages(d, ["hosted.html"], limit=30)
		if found is None:
			t.skip("page: calls that wait for events of the host", "no Chrome")
		else:
			t.check(t.page_ended(found[0]) and t.page_lines(found[0]) == HOSTED, "page: calls that wait for events of the host", t.page_says(found[0]))
	finally:
		del os.environ["RAZOR_WASM_PLUGINS"]
	# The Razor host without the plug-in: the program starts, and ends when
	# it calls the function that nobody provides.
	t.expect_run("launcher without the plug-in: the program ends at the call of the function that nobody provides",
		t.run(["./hosted"], d, t.launcher_env(), name="launcher-without"), status=1, out=b"",
		err=b"razor: razor.test_post_later is not available in this host\n")
	# A plain WASI host cannot start the program at all, and says in its
	# own words that it does not have the "razor" module.
	for host in t.hosts():
		if host.wasi:
			r = t.run(host.command("hosted"), d, host.env, name=host.tag)
			ok = not r.wrong and r.status not in (0, None) and r.out == b"" and b"razor" in r.err
			t.check(ok, "%s: its own error for the module that a plain WASI host does not have" % host.name,
				"status %s, stdout %s, stderr %s" % ("TIME LIMIT" if r.status is None else r.status, t.show(r.out, 40), t.show(r.err, 400)))
	t.skipped_hosts("a program that needs a function of the Razor host")
#}}}

#{{{  def step_mutual ()
def step_mutual():
	d = t.program("blocking", "mutual.occ", html=True, c=["pipe.c"])
	if d is None:
		return
	for host in t.hosts():
		t.expect_run("%s: calls that wake each other" % host.name,
			t.run(host.command("mutual"), d, host.env, name=host.tag), out=text(MUTUAL))
		# the same with standard input open and silent: a host that is
		# asked to wait then waits for input (the keyboard process wants
		# some), and the program must end by itself all the same
		r = t.run(host.command("mutual"), d, host.env, name="%s-open" % host.tag, stdin=t.idle(5.0))
		t.check(r.alone and r.status == 0 and r.out == text(MUTUAL) and r.err == b"",
			"%s: calls that wake each other, with standard input open" % host.name,
			"%sstatus %s, stdout %s, stderr %s" % ("" if r.alone else "still running while standard input was open; ",
				"TIME LIMIT" if r.status is None else r.status, t.show(r.out, 60), t.show(r.err, 200)))
	t.skipped_hosts("calls that wake each other")
	found = t.pages(d, ["mutual.html"], limit=30)
	if found is None:
		t.skip("page: calls that wake each other", "no Chrome")
	else:
		t.check(t.page_ended(found[0]) and t.page_lines(found[0]) == MUTUAL, "page: calls that wake each other", t.page_says(found[0]))
#}}}

STEPS = [("plain", step_plain), ("hosted", step_hosted), ("mutual", step_mutual)]

if __name__ == "__main__":
	wanted = t.begin("blocking")
	for a in wanted:
		if a not in [s for (s, f) in STEPS]:
			sys.exit("blocking.py: do not know %s (see the head of the script)" % a)
	for (name, function) in STEPS:
		if not wanted or name in wanted:
			function()
	sys.exit(t.end())
