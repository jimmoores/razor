#!/usr/bin/env python3
#
#	timers.py -- time in programs of the wasm32 target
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
#	usage: timers.py [OPTION...] [STEP...]     (options: see wasmtest.py)
#
#	Steps (all of them when none is named):
#	  delays   waits from 1 ms to 250 ms take as long as they say; an ALT
#	           with three timer guards and a channel takes them in the
#	           order of their times
#	  pair     two processes that only communicate with each other do not
#	           keep a third from its timer
#	  sleep    a program that only waits uses hardly any processor time
#	  period   a period of 10 ms over three seconds: no drift, and how
#	           late the wake-ups are in each host
#	  wrap     the same programs while the clock wraps round: at the end
#	           of its 32 bits, and at the largest INT
#	  page     the timer programs as pages; and a page whose timers are
#	           held back to one a second, as a browser does with a tab in
#	           the background: slower, and nothing else
#
#	The limits are generous (a wake-up may be 0.4 s late), but they are
#	limits on time: on a busy machine a check can fail for that reason.
#
import re
import sys

import wasmtest as t

DELAYS = b"ok ok ok ok ok \n"
ALT = b"axbc\n"
# the unsigned and the signed end of a 32-bit clock, in microseconds
WRAPS = (("the end of the 32 bits", 1 << 32, b"-+"), ("the largest INT", 1 << 31, b"+-"))

built = {}


def need(name, **how):
	if name not in built:
		built[name] = t.program("timers", name + ".occ", html=True, **how)
	return built[name]


def period_numbers(out):
	m = re.fullmatch(rb"elapsed (\d+) worst (-?\d+) late (\d+)\n", out)
	return None if m is None else tuple(int(g) for g in m.groups())


def check_period(what, out, status):
	numbers = period_numbers(out)
	if status != 0 or numbers is None:
		return t.check(False, what, "status %s, stdout %s" % (status, t.show(out)))
	(elapsed, worst, late) = numbers
	# 300 periods of 10 ms from the first deadline: three seconds and the
	# lateness of the last wake-up, whatever the others were
	ok = 3000000 < elapsed <= 3000000 + worst + 20000 and worst < 400000
	return t.check(ok, what, "three seconds took %d us; the latest wake-up was %d us late, %d of 300 more than 5 ms" % (elapsed, worst, late))


#{{{  def step_delays ()
def step_delays():
	d = need("delays")
	a = need("timeralt")
	if d is None or a is None:
		return
	for host in t.hosts():
		r = t.run(host.command("delays"), d, host.env, name=host.tag)
		if t.expect_run("%s: waits of 1, 10, 50, 100 and 250 ms" % host.name, r, out=DELAYS):
			t.check(r.wall >= 0.411, "%s: ... and they took that long together" % host.name, "%.2f s" % r.wall)
		t.expect_run("%s: an ALT with three timer guards and a channel" % host.name,
			t.run(host.command("timeralt"), a, host.env, name=host.tag), out=ALT)
	t.skipped_hosts("delays and timer guards")
#}}}
#{{{  def step_pair ()
def step_pair():
	d = need("busypair")
	if d is None:
		return
	for host in t.hosts():
		r = t.run(host.command("busypair"), d, host.env, name=host.tag)
		m = re.fullmatch(rb"\.\.\.\.\. messages: (\d+)\n", r.out)
		ok = r.status == 0 and m is not None and int(m.group(1)) > 1000 and 0.5 <= r.wall < 3.0
		t.check(ok, "%s: five ticks of 100 ms beside two processes that communicate without end" % host.name,
			"status %s, stdout %s, %.2f s" % (r.status, t.show(r.out), r.wall))
	t.skipped_hosts("a timer beside a busy pair")
#}}}
#{{{  def step_sleep ()
def step_sleep():
	d = need("sleeper")
	if d is None:
		return
	for host in t.hosts():
		r = t.run(host.command("sleeper"), d, host.env, name=host.tag)
		if t.expect_run("%s: a wait of two seconds and a hundred of 10 ms" % host.name, r, out=b"ab\n"):
			t.check(r.wall >= 3.0 and r.cpu < 1.0, "%s: ... take three seconds and hardly any processor time" % host.name,
				"%.2f s, %.2f s of processor time" % (r.wall, r.cpu))
	t.skipped_hosts("a program that only waits")
#}}}
#{{{  def step_period ()
def step_period():
	d = need("period")
	if d is None:
		return
	for host in t.hosts():
		r = t.run(host.command("period"), d, host.env, name=host.tag)
		check_period("%s: a period of 10 ms for three seconds" % host.name, r.out, r.status)
	t.skipped_hosts("a period of 10 ms")
#}}}
#{{{  def step_wrap ()
def step_wrap():
	dirs = dict((name, need(name)) for name in ("wrap", "delays", "timeralt", "period"))
	if None in dirs.values():
		return
	for (what, at, signs) in WRAPS:
		# the program starts 300 ms before the clock wraps
		start = at - 300000

		def run(name):
			return t.run(t.node_wasi(name + ".wasm", realtime=start), dirs[name], name="wrap-%d" % at)

		t.expect_run("%s: a wait of half a second across it" % what, run("wrap"), out=signs + b" wait ok\n")
		t.expect_run("%s: the waits of 1 to 250 ms" % what, run("delays"), out=DELAYS)
		t.expect_run("%s: the ALT with three timer guards and a channel" % what, run("timeralt"), out=ALT)
		r = run("period")
		check_period("%s: the period of 10 ms" % what, r.out, r.status)
#}}}
#{{{  def step_page ()
def step_page():
	names = ["delays", "timeralt", "busypair", "sleeper", "period"]
	dirs = dict((name, need(name)) for name in names)
	if None in dirs.values():
		return
	shown = {}
	for name in names:
		found = t.pages(dirs[name], [name + ".html"], limit=30, name="page")
		if found is None:
			t.skip("page: the timer programs", "no Chrome")
			return
		shown[name] = found[0]

	def text(name):
		return (shown[name].get("text") or "").strip()

	def ended(name):
		p = shown[name]
		return p.get("state") == "exited" and p.get("status") == 0 and not p.get("errors")

	t.check(ended("delays") and text("delays") == "ok ok ok ok ok", "page: waits of 1, 10, 50, 100 and 250 ms", repr(text("delays")))
	t.check(ended("timeralt") and text("timeralt") == "axbc", "page: an ALT with three timer guards and a channel", repr(text("timeralt")))
	m = re.fullmatch(r"\.\.\.\.\. messages: (\d+)", text("busypair"))
	t.check(ended("busypair") and m is not None and int(m.group(1)) > 1000, "page: five ticks of 100 ms beside two processes that communicate without end", repr(text("busypair")))
	t.check(ended("sleeper") and text("sleeper") == "ab", "page: a wait of two seconds and a hundred of 10 ms", repr(text("sleeper")))
	check_period("page: a period of 10 ms for three seconds", (text("period") + "\n").encode(), shown["period"].get("status"))
	# a tab in the background: the browser lets a timer fire once a second
	d = need("ticks")
	if d is None:
		return
	slow = "(() => { const real = window.setTimeout; window.setTimeout = (f, ms, ...more) => real(f, Math.max(1000, ms || 0), ...more); })()"
	for (what, before, least) in (("page: five waits of 100 ms", None, 0.5), ("page: ... with timers held back to one a second: slower, and nothing else", slow, 5.0)):
		p = t.pages(d, ["ticks.html"], limit=60, name="ticks", before=before)[0]
		ok = p.get("state") == "exited" and p.get("status") == 0 and not p.get("errors") and (p.get("text") or "").strip() == "....." and p.get("seconds", 0) >= least
		t.check(ok, what, "state %s, status %s, %r, %.1f s %s" % (p.get("state"), p.get("status"), p.get("text"), p.get("seconds", 0), p.get("why") or p.get("errors") or ""))
#}}}

STEPS = [("delays", step_delays), ("pair", step_pair), ("sleep", step_sleep), ("period", step_period), ("wrap", step_wrap), ("page", step_page)]

if __name__ == "__main__":
	wanted = t.begin("timers")
	for a in wanted:
		if a not in [s for (s, f) in STEPS]:
			sys.exit("timers.py: do not know %s (see the head of the script)" % a)
	for (name, function) in STEPS:
		if not wanted or name in wanted:
			function()
	sys.exit(t.end())
