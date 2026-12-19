#
#	wasmtest.py -- what the tests of the WebAssembly (wasm32) target share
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
#	A test of this directory is a Python program that builds occam
#	programs with the tools of a cross build tree and runs them in the
#	hosts a program of this target can run in:
#
#	  launcher   the script the driver writes beside the module (node and
#	             the Razor host)
#	  node:wasi  the module as a plain WASI command under node's own WASI
#	  wasmtime   the same under wasmtime, when there is one
#	  page       the page "razor --html" packs, in headless Chrome, when
#	             there is one
#
#	"make check" passes what it knows in the environment; a test started
#	by hand takes the same from options:
#
#	  RAZOR_TEST_BUILD     --build DIR      top of the cross build tree
#	  RAZOR_TEST_SRC       --src DIR        top of the source tree
#	  RAZOR_TEST_OCCBUILD  --occbuild CMD   occbuild with its options
#	  RAZOR_TEST_CC        --cc CMD         C compiler for the target
#	  RAZOR_TEST_CFLAGS    --cflags FLAGS   and its flags
#	  RAZOR_TEST_NODE      --node PROGRAM      ("no" for none: nothing is run)
#	  RAZOR_TEST_WASMTIME  --wasmtime PROGRAM  ("no" for none)
#	  RAZOR_TEST_WORK      --work DIR       scratch (default ./work)
#	  CHROME                                the browser (see cdp.mjs)
#	  RAZOR_TEST_STRICT    --strict         a skipped check fails the test
#
#	Every check prints one line: PASS, FAIL or SKIP and what was checked.
#	The last line counts them.  Exit status: 0 when nothing failed, 1 when
#	something did, 77 when nothing could be checked at all.
#
import json
import os
import shlex
import shutil
import signal
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))

DEADLOCK = b"\nKRoC: program deadlocked (no processes to run)\n"
STOPPED = b"KRoC: application error, stopped. (BNSeterr)\n"
# the status of a program that the run-time system has given up on
BAD_EXIT = 70
# the status of the Razor host for a module that trapped
HOST_TRAP = 134
# the status with which a test, and the runner script of the launchers,
# say "not run": there is no node
NOT_RUN = 77


class Options:
	pass


opt = Options()
results = []
began = time.time()


#{{{  options
def begin(group, argv=None):
	"""Read the environment and the command line of a test and empty its
	scratch directory.  Returns the arguments that are not options."""
	args = list(sys.argv[1:] if argv is None else argv)
	env = os.environ
	opt.group = group
	opt.build = env.get("RAZOR_TEST_BUILD")
	opt.src = env.get("RAZOR_TEST_SRC")
	opt.occbuild = env.get("RAZOR_TEST_OCCBUILD")
	opt.cc = env.get("RAZOR_TEST_CC")
	opt.cflags = env.get("RAZOR_TEST_CFLAGS", "")
	opt.node = env.get("RAZOR_TEST_NODE") or shutil.which("node")
	opt.wasmtime = env.get("RAZOR_TEST_WASMTIME") or shutil.which("wasmtime")
	opt.work = env.get("RAZOR_TEST_WORK", "work")
	opt.strict = env.get("RAZOR_TEST_STRICT", "") not in ("", "0", "no")
	rest = []
	while args:
		a = args.pop(0)
		if a in ("--build", "--src", "--occbuild", "--cc", "--cflags", "--node", "--wasmtime", "--work"):
			if not args:
				sys.exit("%s: %s needs a value" % (group, a))
			setattr(opt, a[2:], args.pop(0))
		elif a == "--strict":
			opt.strict = True
		else:
			rest.append(a)
	if not opt.build or not opt.src:
		sys.exit("%s: the build tree and the source tree are needed (--build, --src; see wasmtest.py)" % group)
	opt.build = os.path.abspath(opt.build)
	opt.src = os.path.abspath(opt.src)
	opt.work = os.path.join(os.path.abspath(opt.work), group)
	if opt.wasmtime in ("", "no"):
		opt.wasmtime = None
	# "no" is what configure found when there is none
	if opt.node in ("", "no"):
		opt.node = None
	if not opt.occbuild:
		opt.occbuild = "%s --in-tree %s --toolchain=kroc" % (shlex.quote(os.path.join(opt.build, "bin", "occbuild")), shlex.quote(opt.build))
	if not os.path.exists(os.path.join(opt.build, "bin", "razor")):
		sys.exit("%s: no compiler driver in %s" % (group, opt.build))
	if not opt.node:
		report("SKIP", "everything", "no node")
		sys.exit(end())
	if not shutil.which(opt.node):
		sys.exit("%s: %s, which is to run the programs, cannot be run" % (group, opt.node))
	shutil.rmtree(opt.work, ignore_errors=True)
	os.makedirs(opt.work)
	return rest
#}}}
#{{{  reporting
def report(state, what, detail=""):
	results.append((state, what))
	line = "%s %s" % (state, what)
	if detail:
		line += ": " + detail
	print(line)
	sys.stdout.flush()


def check(ok, what, detail=""):
	report("PASS" if ok else "FAIL", what, detail)
	return ok


def skip(what, why):
	report("SKIP", what, why)


def show(data, limit=120):
	text = repr(data[:limit])
	if len(data) > limit:
		text += "... (%d bytes)" % len(data)
	return text


def end():
	count = dict((s, len([r for r in results if r[0] == s])) for s in ("PASS", "FAIL", "SKIP"))
	print("wasm32 tests, %s: %d passed, %d failed, %d skipped (%.0f s)" % (
		opt.group, count["PASS"], count["FAIL"], count["SKIP"], time.time() - began))
	if count["FAIL"] or (opt.strict and count["SKIP"]):
		return 1
	if count["PASS"] == 0:
		return NOT_RUN
	return 0
#}}}
#{{{  running a command
class Run:
	"""a finished (or killed) command: status (None: it was still running at
	the time limit; -N: signal N ended it), out, err, wall and cpu seconds,
	wrong (what did not go as the typing wanted, or ""), after (seconds
	from the signal it was sent to its end, or None)"""
	pass


class Typed:
	"""Standard input from a pipe that somebody types into.  CHUNKS is a
	list of (seconds to wait first, bytes to write, what standard output
	must have grown to before the next chunk is written, or None).  The
	pipe is closed after the last chunk unless HOLD is given: then it
	stays open and silent for so many seconds, or until the command ends."""
	def __init__(self, chunks, hold=None):
		self.chunks = chunks
		self.hold = hold


def idle(seconds):
	"""a pipe that stays open and silent"""
	return Typed([], hold=seconds)


def run(cmd, cwd, env=None, name="run", limit=30, stdin=None, sig=None):
	"""Run CMD in CWD.  STDIN: None (/dev/null), the bytes to give it at
	once (the pipe is closed after them), or a Typed.  SIG: (seconds,
	signal): the signal is sent to the command so long after its start,
	and the result says in "after" how many seconds later it had ended."""
	r = Run()
	r.wrong = ""
	r.alone = True
	r.after = None
	sent = None
	outname = os.path.join(cwd, name + ".out")
	errname = os.path.join(cwd, name + ".err")
	start = time.time()
	with open(outname, "wb") as out, open(errname, "wb") as err:
		proc = subprocess.Popen(cmd, cwd=cwd, env=env, stdout=out, stderr=err, start_new_session=True,
				stdin=subprocess.DEVNULL if stdin is None else subprocess.PIPE)
	state = {"status": None, "usage": None}

	def gone():
		if state["usage"] is None:
			(pid, st, usage) = os.wait4(proc.pid, os.WNOHANG)
			if pid == proc.pid:
				state["status"] = os.WEXITSTATUS(st) if os.WIFEXITED(st) else -os.WTERMSIG(st)
				state["usage"] = usage
		return state["usage"] is not None

	def wait_until(deadline):
		while not gone() and time.time() < deadline:
			time.sleep(0.01)

	def seen():
		with open(outname, "rb") as f:
			return f.read()

	try:
		if isinstance(stdin, bytes):
			proc.stdin.write(stdin)
			proc.stdin.close()
		elif isinstance(stdin, Typed):
			for (delay, data, expect) in stdin.chunks:
				wait_until(time.time() + delay)
				proc.stdin.write(data)
				proc.stdin.flush()
				if expect is not None:
					deadline = time.time() + 10
					while seen() != expect and not gone() and time.time() < deadline:
						time.sleep(0.02)
					if seen() != expect:
						r.wrong = "after %s was written the output was %s, not %s" % (show(data), show(seen()), show(expect))
						break
			if stdin.hold is not None:
				wait_until(time.time() + stdin.hold)
				# did it end while the pipe was still open?
				r.alone = gone()
			proc.stdin.close()
	except (BrokenPipeError, OSError):
		pass
	if sig is not None:
		wait_until(start + sig[0])
		if not gone():
			sent = time.time()
			os.kill(proc.pid, sig[1])
	wait_until(start + limit)
	r.wall = time.time() - start
	if sent is not None and gone():
		r.after = start + r.wall - sent
	if not gone():
		# whatever the command started must not outlive it
		try:
			os.killpg(proc.pid, signal.SIGKILL)
		except (ProcessLookupError, PermissionError):
			pass
		(pid, st, usage) = os.wait4(proc.pid, 0)
		state["usage"] = usage
	else:
		try:
			os.killpg(proc.pid, signal.SIGKILL)
		except (ProcessLookupError, PermissionError):
			pass
	proc.returncode = 0 if state["status"] is None else state["status"]
	if proc.stdin is not None:
		try:
			proc.stdin.close()
		except (BrokenPipeError, OSError):
			pass
	r.status = state["status"]
	r.cpu = state["usage"].ru_utime + state["usage"].ru_stime
	r.out = seen()
	with open(errname, "rb") as f:
		r.err = f.read()
	return r


def expect_run(what, r, status=0, out=b"", err=b""):
	"""the usual check of a run: status and both streams, byte for byte
	(None, or "any" for the status: anything; a function: it says whether
	the status or the bytes are right)"""
	wrong = []
	if r.wrong:
		wrong.append(r.wrong)
	if callable(status):
		if not status(r.status):
			wrong.append("status %s is not what was expected" % ("TIME LIMIT" if r.status is None else r.status))
	elif status != "any" and r.status != status:
		wrong.append("status %s, expected %s" % ("TIME LIMIT" if r.status is None else r.status, "TIME LIMIT" if status is None else status))
	for (stream, got, want) in (("stdout", r.out, out), ("stderr", r.err, err)):
		if want is None:
			continue
		if callable(want):
			if not want(got):
				wrong.append("%s %s is not what was expected" % (stream, show(got)))
		elif got != want:
			wrong.append("%s %s, expected %s" % (stream, show(got), show(want)))
	return check(not wrong, what, "; ".join(wrong) if wrong else "status %s, stdout %s, stderr %s" % (
		"TIME LIMIT" if r.status is None else r.status, show(r.out, 40), show(r.err, 60)))
#}}}
#{{{  building
def fresh(name):
	d = os.path.join(opt.work, name)
	shutil.rmtree(d, ignore_errors=True)
	os.makedirs(d)
	return d


def logged(cmd, cwd, name, env=None):
	"""Run a build command; its output goes to NAME.log.  True when it
	succeeded and the linker had nothing to say (a call that does not match
	its definition is only a warning to wasm-ld, and a trap when it runs)."""
	path = os.path.join(cwd, name + ".log")
	with open(path, "wb") as log:
		log.write((" ".join(shlex.quote(c) for c in cmd) + "\n").encode())
		log.flush()
		rc = subprocess.call(cmd, cwd=cwd, env=env, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT)
	with open(path, "rb") as log:
		text = log.read()
	return rc == 0 and b"wasm-ld" not in text.split(b"\n", 1)[1] and b"signature mismatch" not in text


def razor(cwd, name, source, html=False, opts=()):
	"""build a program with the compiler driver of the build tree"""
	cmd = [os.path.join(opt.build, "bin", "razor"), "--in-tree", opt.build] + list(opts)
	if html:
		cmd.append("--html")
	return logged(cmd + ["-o", name, source], cwd, "build-" + name)


def occbuild(cwd, source, html=False, stop=False, opts=(), mode="--program", objects=(), log=None):
	"""build a program (or with the mode --object, an object) with occbuild,
	which finds the libraries of the tree"""
	cmd = shlex.split(opt.occbuild)
	ropts = list(opts)
	if html:
		ropts.append("--html")
	if stop:
		ropts.append("-S")
	if ropts:
		cmd += ["--razor-opts", " ".join(ropts)]
	return logged(cmd + [mode, source] + list(objects), cwd, log or ("build-" + os.path.splitext(source)[0]))


def cc(cwd, source):
	"""compile a C file for the target; the object's name, or None"""
	if not opt.cc:
		return None
	obj = os.path.splitext(source)[0] + ".o"
	cmd = shlex.split(opt.cc) + shlex.split(opt.cflags) + ["-c", source, "-o", obj]
	return obj if logged(cmd, cwd, "cc-" + os.path.splitext(source)[0]) else None


def program(directory, source, where=None, html=False, stop=False, opts=(), c=(), also=()):
	"""Copy SOURCE (and the C files C, and the files ALSO) from DIRECTORY
	of this test directory to the scratch directory WHERE (default: one
	named after the program) and build it there.  Returns the scratch
	directory, or None when the program could not be built (reported)."""
	name = os.path.splitext(source)[0]
	d = where or fresh(name + ("-stop" if stop else ""))
	objects = []
	for f in [source] + list(c) + list(also):
		shutil.copy(os.path.join(HERE, directory, f), d)
	for f in c:
		obj = cc(d, f)
		if obj is None:
			check(False, "build " + source, "%s does not compile: see %s" % (f, os.path.join(d, "cc-" + os.path.splitext(f)[0] + ".log")))
			return None
		objects.append(obj)
	if not occbuild(d, source, html=html, stop=stop, opts=opts, objects=objects):
		check(False, "build " + source + (" (STOP mode)" if stop else ""), "see %s" % os.path.join(d, "build-" + name + ".log"))
		return None
	return d
#}}}
#{{{  the hosts
def launcher_env():
	"""the environment in which the launcher scripts use the Razor host of the build tree"""
	env = dict(os.environ)
	env["RAZOR_WASM_RUNNER"] = "%s %s" % (opt.node, os.path.join(opt.build, "runtime", "wasmhost", "razor-node.mjs"))
	return env


def node_wasi(module, args=(), realtime=None):
	"""the command that runs MODULE as a WASI command under node; REALTIME:
	the microseconds at which its real-time clock starts"""
	clock = [] if realtime is None else ["--realtime-us", str(realtime)]
	return [opt.node, "--no-warnings", os.path.join(HERE, "wasi-run.mjs")] + clock + [module] + list(args)


class Host:
	"""a way to run a program from the command line: name, and
	command (program name, arguments) -> (command, environment)"""
	def __init__(self, name, command, env):
		self.name = name
		self.tag = name.replace(":", "-")
		self.command = command
		self.env = env
		# a plain WASI command (the Razor host is not there)
		self.wasi = name != "launcher"


def hosts(wasi=True):
	"""the command-line hosts there are (without WASI: the launcher only)"""
	found = [Host("launcher", lambda name, args=(): ["./" + name] + list(args), launcher_env())]
	if wasi:
		found.append(Host("node:wasi", lambda name, args=(): node_wasi(name + ".wasm", args), None))
		if opt.wasmtime:
			found.append(Host("wasmtime", lambda name, args=(): [opt.wasmtime, "--dir", ".", name + ".wasm"] + list(args), None))
	return found


def skipped_hosts(what):
	"""say which hosts a check could not be made in"""
	if not opt.wasmtime:
		skip("wasmtime: " + what, "no wasmtime")


def pages(cwd, files, limit=15, keys=None, query="", name="pages", steps=None, before=None, together=False):
	"""Open packed pages one after the other (or TOGETHER, each in a tab) in
	one headless Chrome and wait for each program to end.  A page is a
	file, or an address that begins with http.  Returns a list with a dict
	for each page (state, status, text, line, errors, console, seconds,
	timeout, values), or None when there is no Chrome (reported as skipped
	by the caller)."""
	cmd = [opt.node, os.path.join(HERE, "page.mjs"), "--cdp", os.path.join(opt.src, "runtime", "wasmhost", "tests", "cdp.mjs"),
		"--limit", str(limit)]
	if keys is not None:
		cmd += ["--keys", keys]
	if query:
		cmd += ["--query", query]
	if steps is not None:
		cmd += ["--steps", json.dumps(steps)]
	if before is not None:
		cmd += ["--before", before]
	if together:
		cmd.append("--together")
	# the browser may take a minute to start (page.mjs)
	r = run(cmd + list(files), cwd, name=name, limit=75 + (limit + 5) * len(files))
	if r.status == 77:
		return None
	found = []
	for line in r.out.decode("utf-8", "replace").splitlines():
		try:
			found.append(json.loads(line))
		except ValueError:
			pass
	while len(found) < len(files):
		found.append({"page": files[len(found)], "error": "no answer from the browser (status %s): %s" % (r.status, show(r.err, 300))})
	return found


def page_ended(p, status=0):
	"""whether the program of a page (a dict of pages ()) has ended with
	STATUS and the page had no errors"""
	return not p.get("error") and p.get("state") == "exited" and p.get("status") == status and not p.get("errors")


def page_lines(p):
	"""what the terminal of a page shows: its lines, without the blanks at
	their ends"""
	return [line.rstrip() for line in (p.get("text") or "").rstrip().split("\n")]


def page_says(p):
	"""a few words on the state of a page, for a report"""
	return "state %s, status %s, %r %s" % (p.get("state"), p.get("status"), (p.get("text") or "")[-200:],
		p.get("error") or p.get("why") or p.get("errors") or "")


def pty(cmd, script, cwd, env=None, name="pty", limit=60):
	"""Run CMD on a pseudo-terminal and play SCRIPT to it (see
	runtime/wasmhost/tests/ptyrun.py).  Returns its result (output, status,
	modes, error) as a dict."""
	tool = os.path.join(opt.src, "runtime", "wasmhost", "tests", "ptyrun.py")
	r = run([sys.executable, tool, json.dumps(script)] + list(cmd), cwd, env=env, name=name, limit=limit)
	try:
		return json.loads(r.out.decode("utf-8", "replace"))
	except ValueError:
		return {"output": "", "status": None, "modes": {}, "error": "ptyrun.py: status %s, %s" % (r.status, show(r.err, 300))}
#}}}
