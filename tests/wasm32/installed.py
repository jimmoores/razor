#!/usr/bin/env python3
#
#	installed.py -- programs built and run with the installed tools alone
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
#	usage: installed.py --bindir DIR --src DIR [--work DIR] [--wasmtime PROGRAM]
#
#	DIR of --bindir is where "make install" put the tools of a wasm32 cross
#	tree (<target>-razor, <target>-occbuild, the runner); that directory on
#	PATH is all a user needs.  Checked: hello world with the course
#	library, a packed page, and a program that uses the host i/o library
#	(its command line, a file with a relative name, the end through
#	so.exit), under the installed runner and under wasmtime; programs
#	started through symbolic links to their launchers; and that the setup
#	scripts of the installation change PATH and MANPATH only (it can share
#	its prefix with a native Razor).  Without node (the runner says so with
#	status 77) only what the tools build is checked, and what wasmtime runs.
#
import glob
import os
import re
import shutil
import subprocess
import sys

import wasmtest as t
from wasmtest import opt

HELLO = b"Hello World\r\n"


def tool(bindir, name):
	"""the installed tool NAME, whatever prefix the installation gave it
	(in a prefix shared with a native Razor, the one for wasm32)"""
	found = sorted(glob.glob(os.path.join(bindir, "wasm32*-" + name)), key=len)
	if not found:
		found = sorted(glob.glob(os.path.join(bindir, "*" + name)), key=len)
	return os.path.basename(found[0]) if found else None


def environment(cmd):
	"""the environment of the program that CMD ends with, as a dict"""
	out = subprocess.run(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
		env={"PATH": "/usr/bin:/bin", "HOME": os.environ.get("HOME", "/"), "PKG_CONFIG_PATH": "/pkg/config",
			"LD_LIBRARY_PATH": "/ld/library", "DYLD_LIBRARY_PATH": "/dyld/library", "ACLOCAL": "aclocal -I /m4"}).stdout
	return dict(v.split(b"=", 1) for v in out.split(b"\0") if b"=" in v)


def check_setup(bindir):
	"""the setup scripts change PATH (and MANPATH) and nothing else"""
	# The environment is shown by this Python: env, like the other programs
	# of macOS itself, never sees the dynamic linker's variables (DYLD_*).
	show = os.path.join(opt.work, "show-environment.py")
	with open(show, "w") as f:
		f.write("import os, sys\nsys.stdout.write(''.join('%s=%s\\0' % kv for kv in os.environ.items()))\n")
	py = sys.executable
	shells = [("razor-setup.sh", "/bin/sh",
		lambda f: ["/bin/sh", "-c", '. "$3" && exec "$1" "$2"', "sh", py, show, f],
		["/bin/sh", "-c", 'exec "$1" "$2"', "sh", py, show])]
	if os.path.exists("/bin/csh"):
		shells.append(("razor-setup.csh", "/bin/csh",
			lambda f: ["/bin/csh", "-f", "-c", 'source "%s" && exec "%s" "%s"' % (f, py, show)],
			["/bin/csh", "-f", "-c", 'exec "%s" "%s"' % (py, show)]))
	else:
		t.skip("the installed razor-setup.csh", "no /bin/csh")
	for (name, shell, sourced, plain) in shells:
		script = tool(bindir, name)
		if not script:
			t.check(False, "the installed setup script *%s" % name, "not in %s" % bindir)
			continue
		before = environment(plain)
		after = environment(sourced(os.path.join(bindir, script)))
		changed = sorted(k.decode() for k in set(before) | set(after) if before.get(k) != after.get(k))
		path = after.get(b"PATH", b"").split(b":")
		t.check(set(changed) <= set(["PATH", "MANPATH"]) and path[1:] == before.get(b"PATH", b"").split(b":"),
			"%s sourced by %s: PATH has one more directory at its head and nothing but MANPATH changes as well" % (script, shell),
			"changed: %s; PATH %s" % (", ".join(changed) or "nothing", t.show(after.get(b"PATH", b""), 200)))


def main(argv):
	args = list(argv)
	bindir = None
	opt.group = "installed"
	opt.src = None
	opt.work = "work"
	opt.wasmtime = shutil.which("wasmtime")
	opt.strict = os.environ.get("RAZOR_TEST_STRICT", "") not in ("", "0", "no")
	while args:
		a = args.pop(0)
		if a in ("--bindir", "--src", "--work", "--wasmtime") and args:
			if a == "--bindir":
				bindir = os.path.abspath(args.pop(0))
			else:
				setattr(opt, a[2:], args.pop(0))
		else:
			sys.exit("installed.py: do not know %s (see the head of the script)" % a)
	if not bindir or not opt.src:
		sys.exit("installed.py: --bindir and --src are needed")
	if opt.wasmtime in ("", "no"):
		opt.wasmtime = None
	opt.src = os.path.abspath(opt.src)
	opt.work = os.path.join(os.path.abspath(opt.work), "installed")
	shutil.rmtree(opt.work, ignore_errors=True)
	os.makedirs(opt.work)
	occbuild = tool(bindir, "occbuild")
	razor = tool(bindir, "razor")
	if not occbuild or not razor:
		t.check(False, "the installed tools", "no *occbuild or no *razor in %s" % bindir)
		return t.end()
	check_setup(bindir)

	d = t.fresh("programs")
	env = dict(os.environ)
	env["PATH"] = bindir + os.pathsep + env.get("PATH", "")
	env.pop("RAZOR_WASM_RUNNER", None)
	clean = dict(os.environ)
	clean.pop("RAZOR_WASM_RUNNER", None)

	node = True
	shutil.copy(os.path.join(opt.src, "examples", "course", "examples", "hello_world.occ"), d)
	if t.check(t.logged([occbuild, "--program", "hello_world.occ"], d, "build-hello_world", env),
			"build hello_world.occ with the installed %s (its directory on PATH)" % occbuild):
		r = t.run(["./hello_world"], d, clean)
		if r.status == t.NOT_RUN:
			node = False
			t.skip("./hello_world with the installed runner", "no node: " + t.show(r.err.split(b"\n")[0]))
		else:
			t.expect_run("./hello_world with the installed runner", r, out=HELLO)
			# a launcher started through a symbolic link runs the module
			# beside the file that the link leads to
			os.makedirs(os.path.join(d, "linked"))
			os.symlink("../hello_world", os.path.join(d, "linked", "hello"))
			t.expect_run("linked/hello (a symbolic link to ../hello_world) with the installed runner",
				t.run(["linked/hello"], d, clean, name="linked-hello"), out=HELLO)
	# a page is packed by node as well
	if not node:
		t.skip("a page built with the installed %s --html" % razor, "no node")
	elif t.check(t.logged([razor, "--html", "-o", "justskip", os.path.join(opt.src, "tests", "trivial", "justskip.occ")], d, "build-justskip", env),
			"build justskip.occ with the installed %s --html" % razor):
		t.expect_run("./justskip with the installed runner", t.run(["./justskip"], d, clean, name="justskip"))
		t.check(os.path.exists(os.path.join(d, "justskip.html")), "the installed driver wrote justskip.html")
	# a library with a native part, which the installed tools find by themselves
	shutil.copy(os.path.join(t.HERE, "light", "sptest.occ"), d)
	if not t.check(t.logged([occbuild, "--program", "sptest.occ"], d, "build-sptest", env),
			"build sptest.occ (host i/o library) with the installed %s" % occbuild):
		return t.end()
	args = ["one", "two words", "three"]
	runners = []
	if node:
		runners.append(("the installed runner", "launcher", ["./sptest"], clean, b"./sptest"))
	else:
		t.skip("sptest with the installed runner", "no node")
	if opt.wasmtime:
		runners.append(("wasmtime --dir .", "wasmtime", [opt.wasmtime, "--dir", ".", "sptest.wasm"], None, b"sptest.wasm"))
	else:
		t.skip("sptest.wasm as a WASI command under wasmtime", "no wasmtime")
	written = os.path.join(d, "sptest-out.txt")
	for (how, tag, cmd, e, name) in runners:
		if os.path.exists(written):
			os.remove(written)
		r = t.run(cmd + args, d, e, name="sptest-" + tag)
		if t.expect_run("sptest one \"two words\" three, %s: its command line, and a file written" % how, r,
				out=b"args=[" + name + b" one two words three]\nfile written\n"):
			text = b""
			if os.path.exists(written):
				with open(written, "rb") as f:
					text = f.read()
			t.check(text == b"written by sptest\n", "... and the file has what was written", t.show(text))
	# through a chain of symbolic links, argument 0 is the name the program
	# was started under, as for a native program (Razor's host takes it from
	# RAZOR_WASM_NAME, which the launcher sets)
	if node:
		os.makedirs(os.path.join(d, "chain"))
		os.symlink(os.path.join(d, "sptest"), os.path.join(d, "chain", "far"))
		os.symlink("far", os.path.join(d, "chain", "near"))
		if os.path.exists(written):
			os.remove(written)
		r = t.run(["chain/near"] + args, d, clean, name="sptest-chain")
		m = re.match(rb"^args=\[(.*) one two words three\]\nfile written\n$", r.out)
		if t.check(r.status == 0 and m is not None and r.err == b"" and os.path.exists(written),
				"chain/near (a link to an absolute link to ./sptest) with the installed runner: it runs, with its arguments",
				"status %s, stdout %s, stderr %s" % (r.status, t.show(r.out, 200), t.show(r.err))):
			name = m.group(1)
			if name == b"chain/near":
				t.check(True, "... and its argument 0 is chain/near")
			else:
				t.check(False, "... and its argument 0 is chain/near", t.show(name))
	return t.end()


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
