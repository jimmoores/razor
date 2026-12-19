#!/usr/bin/env python3
#
#	driver.py -- what the compiler driver does for the wasm32 target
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
#	usage: driver.py [OPTION...] [STEP...]     (options: see wasmtest.py)
#
#	Steps (all of them when none is named):
#	  trig     SIN, COS, TAN, DSIN, DCOS and DTAN without a library: the
#	           driver gives the compiler -zzs, as for i386, and the values
#	           are those of a native i386 program
#	  page     the page beside a program: one that razor --html wrote goes
#	           when the program is linked again, one that the programmer
#	           wrote stays (only --html replaces it); occbuild --clean
#	           removes only the packer's page too
#	  links    the launcher started through symbolic links (relative and
#	           absolute ones, a chain of them, found on PATH, run by dash)
#	           runs the module beside the file that the links lead to, with
#	           the host of the tree and with another runner; the name it
#	           was started under is the program's argument 0, and
#	           RAZOR_WASM_NAME, which carries it, is not in the program's
#	           environment
#	  target   --target is the driver's own option only where its loop of
#	           options would read an option: in the value of --cc-opts or
#	           --linkcc it is the C compiler's
#
import os
import re
import shlex
import shutil
import sys

import wasmtest as t
from wasmtest import opt

# what a native i386 program prints for the sine, cosine and tangent of 0.5
TRIG = b"0.47942555\n0.87758255\n0.546302497\n0.47942553860420301\n0.87758256189037276\n0.54630248984379048\n"

# the note that razor-pack.mjs writes into every page, among its first lines
PACKED = b"written by razor-pack.mjs"

ARGS = ["one", "two words", "three"]


def read(path):
	with open(path, "rb") as f:
		return f.read()


def write(path, data, mode=None):
	with open(path, "wb") as f:
		f.write(data)
	if mode is not None:
		os.chmod(path, mode)


def razor_cmd(opts):
	return [os.path.join(opt.build, "bin", "razor"), "--in-tree", opt.build] + list(opts)


#{{{  def step_trig ()
def step_trig():
	d = t.program("driver", "trig.occ")
	if d is None:
		return
	for host in t.hosts():
		t.expect_run("trig.occ (no maths.module), %s: the values of i386" % host.name,
			t.run(host.command("trig"), d, host.env, name="trig-" + host.tag), out=TRIG)
	t.skipped_hosts("trig.occ")
#}}}
#{{{  def step_page ()
def step_page():
	d = t.fresh("page")
	shutil.copy(os.path.join(opt.src, "tests", "trivial", "justskip.occ"), d)
	mine = os.path.join(d, "mine.html")
	packed = os.path.join(d, "packed.html")
	own = b"<!DOCTYPE html>\n<title>mine</title>\n<p>The programmer's own page about this program; razor-pack.mjs did not write it.</p>\n"

	write(mine, own)
	if t.check(t.razor(d, "mine", "justskip.occ"), "build justskip.occ as mine, beside the programmer's own mine.html"):
		t.check(os.path.exists(mine) and read(mine) == own, "... mine.html is as it was",
			t.show(read(mine)) if os.path.exists(mine) else "it is gone")
	if t.check(t.razor(d, "packed", "justskip.occ", html=True), "build justskip.occ as packed with --html"):
		head = b"\n".join(read(packed).split(b"\n")[:100]) if os.path.exists(packed) else b""
		t.check(PACKED in head, "... it wrote packed.html, with the packer's note among its first 100 lines")
		if t.check(t.razor(d, "packed", "justskip.occ"), "build packed again, without --html"):
			t.check(not os.path.exists(packed), "... the page of the old program is gone")
	if t.check(t.razor(d, "mine", "justskip.occ", html=True), "build mine again with --html"):
		page = read(mine) if os.path.exists(mine) else b""
		t.check(PACKED in page and page != own, "... --html replaced the programmer's mine.html with the page of the program")

	# occbuild --clean (make clean) follows the same rule
	kept = os.path.join(d, "kept.html")
	write(kept, own)
	if t.check(t.razor(d, "kept", "justskip.occ"), "build justskip.occ as kept, beside the programmer's own kept.html") and \
	   t.check(t.razor(d, "packed", "justskip.occ", html=True), "build packed with --html again"):
		if t.check(t.logged(shlex.split(opt.occbuild) + ["--clean", "kept", "packed"], d, "clean"), "occbuild --clean kept packed"):
			t.check(not os.path.exists(os.path.join(d, "kept.wasm")) and not os.path.exists(os.path.join(d, "packed.wasm")),
				"... the two modules are gone")
			t.check(os.path.exists(kept) and read(kept) == own, "... kept.html, the programmer's page, is as it was",
				t.show(read(kept)) if os.path.exists(kept) else "it is gone")
			t.check(not os.path.exists(packed), "... packed.html, the packer's page, is gone")
#}}}
#{{{  def step_links ()
def step_links():
	d = t.fresh("links")
	if t.program("light", "sptest.occ", where=d) is None:
		return
	proj = os.path.join(d, "proj")
	os.makedirs(proj)
	for f in ("sptest", "sptest.wasm"):
		os.rename(os.path.join(d, f), os.path.join(proj, f))
	# and one that says whether RAZOR_WASM_NAME is in its environment
	envname = t.program("driver", "envname.occ", where=proj)
	module = os.path.join(proj, "sptest.wasm")
	for sub in ("bin", "chain"):
		os.makedirs(os.path.join(d, sub))
	# (link, what it leads to, how)
	links = [
		("bin/rel", "../proj/sptest", "a relative link"),
		("bin/abs", os.path.join(proj, "sptest"), "an absolute link"),
		("bin/again", "rel", "a link to a link beside it"),
		("chain/hop", "../bin/again", "a chain of three relative links"),
		("chain/far", os.path.join(d, "chain", "hop"), "an absolute link to that chain"),
	]
	for (link, to, how) in links:
		os.symlink(to, os.path.join(d, link))

	# what the launcher gives its runner: the module the links lead to, and
	# the name it was started under (none when it was not started through a link)
	runner = os.path.join(d, "show-runner")
	write(runner, b"#! /bin/sh\nprintf 'module %s\\n' \"$1\"\nprintf 'name %s\\n' \"${RAZOR_WASM_NAME-(none)}\"\nshift\nprintf 'argument %s\\n' \"$@\"\n", 0o755)
	shown = dict(os.environ)
	shown["RAZOR_WASM_RUNNER"] = runner
	shown["RAZOR_WASM_NAME"] = "left over"
	r = t.run(["proj/sptest"] + ARGS, d, shown, name="show-direct")
	t.expect_run("the launcher started by its own name gives the runner its module, and no RAZOR_WASM_NAME", r,
		out=b"module proj/sptest.wasm\nname (none)\nargument one\nargument two words\nargument three\n")
	for (link, to, how) in links:
		r = t.run([link] + ARGS, d, shown, name="show-" + link.replace("/", "-"))
		lines = r.out.split(b"\n")
		given = lines[0][len(b"module "):].decode() if lines[0].startswith(b"module ") else ""
		ok = (r.status == 0 and given.endswith(".wasm") and os.path.exists(os.path.join(d, given))
			and os.path.samefile(os.path.join(d, given), module)
			and lines[1:] == [b"name " + link.encode(), b"argument one", b"argument two words", b"argument three", b""])
		t.check(ok, "through %s (%s): the runner gets the module beside the launcher and RAZOR_WASM_NAME=%s" % (how, link, link),
			"status %s, stdout %s, stderr %s" % (r.status, t.show(r.out, 300), t.show(r.err)))

	# the program itself, with the host of the tree
	env = t.launcher_env()
	names = []
	runs = [(link, [link], env, how) for (link, to, how) in links]
	path = dict(env)
	path["PATH"] = os.path.join(d, "bin") + os.pathsep + path.get("PATH", "")
	runs.append((os.path.join(d, "bin", "rel"), ["rel"], path, "the relative link, found on PATH"))
	if os.path.exists("/bin/dash"):
		runs.append(("bin/again", ["/bin/dash", "bin/again"], env, "the link to a link, run by dash"))
	else:
		t.skip("the launcher run by dash through a link", "no /bin/dash")
	written = os.path.join(d, "sptest-out.txt")
	for (name, cmd, e, how) in runs:
		if os.path.exists(written):
			os.remove(written)
		r = t.run(cmd + ARGS, d, e, name="run-" + re.sub(r"[^A-Za-z0-9]+", "-", " ".join(cmd)))
		m = re.match(rb"^args=\[(.*) one two words three\]\nfile written\n$", r.out)
		ok = r.status == 0 and m is not None and r.err == b"" and os.path.exists(written) and read(written) == b"written by sptest\n"
		if t.check(ok, "launcher through %s: the program runs, sees its arguments and writes its file" % how,
				"status %s, stdout %s, stderr %s" % (r.status, t.show(r.out, 200), t.show(r.err))):
			names.append((name, m.group(1).decode()))
	argument0(names, "with the host of the tree")
	# the host takes RAZOR_WASM_NAME out of the program's environment
	if envname is not None:
		os.symlink("../proj/envname", os.path.join(d, "bin", "envname"))
		t.expect_run("a program started through a link does not find RAZOR_WASM_NAME in its environment, with the host of the tree",
			t.run(["bin/envname"], d, env, name="run-envname"), out=b"no RAZOR_WASM_NAME\n")

	# another runner (a WASI runtime) gets the module the links lead to as well
	if opt.wasmtime:
		other = dict(os.environ)
		other["RAZOR_WASM_RUNNER"] = "%s --dir=." % opt.wasmtime
		if os.path.exists(written):
			os.remove(written)
		r = t.run(["chain/far"] + ARGS, d, other, name="run-wasmtime")
		ok = r.status == 0 and r.out.endswith(b" one two words three]\nfile written\n") and os.path.exists(written)
		t.check(ok, "RAZOR_WASM_RUNNER=\"wasmtime --dir=.\" through an absolute link to a chain of links",
			"status %s, stdout %s, stderr %s" % (r.status, t.show(r.out, 200), t.show(r.err)))
	else:
		t.skip("RAZOR_WASM_RUNNER=wasmtime through links", "no wasmtime")


def argument0(names, how):
	"""NAMES: (the name a launcher was started under, argument 0 of its
	program).  Razor's host takes argument 0 from RAZOR_WASM_NAME, which
	the launcher sets when it was started through a link."""
	if not names:
		return
	wrong = ["%s: %s" % (name, got) for (name, got) in names if got != name]
	if not wrong:
		t.check(True, "argument 0 of a program started through a link is the name it was started under, %s" % how,
			", ".join(got for (name, got) in names))
	else:
		t.check(False, "argument 0 of a program started through a link is the name it was started under, %s" % how, "; ".join(wrong))
#}}}
#{{{  def step_target ()
def step_target():
	d = t.fresh("target")
	shutil.copy(os.path.join(opt.src, "tests", "trivial", "justskip.occ"), d)
	r = t.run(razor_cmd(["--version"]), d, name="version")
	m = re.search(rb"targeting (\S+)", r.out + r.err)
	canonical = m.group(1).decode() if m else "wasm32-unknown-wasi"
	builds = [
		("cc1", ["--cc-opts", "--target=wasm32-wasip1"], "a --target of the C compiler as the next argument of --cc-opts"),
		("cc2", ["--cc-opts", "-O1 --target=wasm32-wasip1"], "a --target of the C compiler inside the value of --cc-opts"),
		("own1", ["--target=wasm32"], "--target=wasm32 (the driver's own target)"),
		("own2", ["--target", canonical], "--target %s (the driver's own target, two arguments)" % canonical),
	]
	if opt.cc:
		builds.append(("link1", ["--linkcc", "%s --target=wasm32-wasip1" % opt.cc], "a --target of the C compiler inside the value of --linkcc"))
	else:
		t.skip("a --target of the C compiler inside the value of --linkcc", "the C compiler of the target is not known (--cc)")
	for (name, opts, how) in builds:
		if t.check(t.razor(d, name, "justskip.occ", opts=opts), "build with %s" % how):
			t.expect_run("... and the program runs", t.run(["./" + name], d, t.launcher_env(), name="run-" + name))
	for (opts, status, says) in (
			(["--target="], 1, b": --target needs the name of a target\n"),
			(["--target=nosuchcpu-none-nowhere"], 1, b": no Razor that compiles for nosuchcpu-none-nowhere is installed")):
		r = t.run(razor_cmd(opts + ["-o", "never", "justskip.occ"]), d, name="refused")
		t.check(r.status == status and says in r.err and not os.path.exists(os.path.join(d, "never.wasm")),
			"razor %s: status %d, and it says so" % (" ".join(opts), status),
			"status %s, stdout %s, stderr %s" % (r.status, t.show(r.out), t.show(r.err, 300)))
#}}}

STEPS = [("trig", step_trig), ("page", step_page), ("links", step_links), ("target", step_target)]

if __name__ == "__main__":
	wanted = t.begin("driver")
	for a in wanted:
		if a not in [s for (s, f) in STEPS]:
			sys.exit("driver.py: do not know %s (see the head of the script)" % a)
	for (name, function) in STEPS:
		if not wanted or name in wanted:
			function()
	sys.exit(t.end())
