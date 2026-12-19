#!/usr/bin/env python3
#
#	ptyrun.py -- run a command on a pseudo-terminal and play a script to it
#	Copyright (C) 2026 The Razor developers
#
#	usage: python3 ptyrun.py SCRIPT COMMAND [ARGUMENT]...
#
#	SCRIPT is a JSON array of steps, each an object with one of
#	  {"expect": TEXT}   wait until the output so far contains TEXT
#	  {"send": TEXT}     type TEXT
#	  {"sleep": MS}      wait
#	  {"mode": NAME}     record the terminal's mode under NAME
#	  {"waitmode": MODE} wait until the terminal's mode has the values
#	                     of MODE, e.g. {"echo": false}
#	  {"stopped": true}  wait until the command has stopped itself
#	  {"signal": NAME}   send the signal (INT, TERM, HUP, QUIT, CONT, TSTP)
#	and optionally "timeout": SECONDS (default 10).  The result is
#	printed as a JSON object: output (everything the command wrote),
#	status (exit status, or -N when signal N ended it), modes ({NAME:
#	{"echo": bool, "canonical": bool, "signals": bool}} plus "end" for
#	the mode after the command has gone), error (a step that failed),
#	times (when each step was done) and ended (when the end of the
#	command was seen), in seconds since the command was started.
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

import sys, os, pty, json, select, signal, termios, time

#{{{  def mode(fd)
def mode(fd):
	lflag = termios.tcgetattr(fd)[3]
	return {
		"echo": bool(lflag & termios.ECHO),
		"canonical": bool(lflag & termios.ICANON),
		"signals": bool(lflag & termios.ISIG)
	}
#}}}
#{{{  def main()
def main():
	script = json.loads(sys.argv[1])
	command = sys.argv[2:]
	result = { "output": "", "status": None, "modes": {}, "error": None, "times": [], "ended": None }
	output = b""

	pid, fd = pty.fork()
	if pid == 0:
		try:
			os.execvp(command[0], command)
		finally:
			os._exit(127)
	started = time.time()

	def pump(seconds):
		"""Collect output for up to SECONDS; False once the command has closed the terminal."""
		nonlocal output
		ready, _, _ = select.select([fd], [], [], seconds)
		if not ready:
			return True
		try:
			data = os.read(fd, 65536)
		except OSError:
			return False
		if not data:
			return False
		output += data
		return True

	open_ = True
	for step in script:
		deadline = time.time() + step.get("timeout", 10)
		if "expect" in step:
			want = step["expect"].encode()
			while want not in output and open_ and time.time() < deadline:
				open_ = pump(0.05)
			if want not in output:
				result["error"] = "expected %r, the output was %r" % (step["expect"], output.decode(errors="replace"))
				break
		elif "send" in step:
			os.write(fd, step["send"].encode())
		elif "sleep" in step:
			end = time.time() + step["sleep"] / 1000.0
			while open_ and time.time() < end:
				open_ = pump(max(0.0, min(0.05, end - time.time())))
		elif "mode" in step:
			result["modes"][step["mode"]] = mode(fd)
		elif "waitmode" in step:
			want = step["waitmode"]
			while time.time() < deadline:
				have = mode(fd)
				if all(have[k] == v for k, v in want.items()):
					break
				if open_:
					open_ = pump(0.02)
				else:
					time.sleep(0.02)
			else:
				result["error"] = "the terminal did not get the mode %r" % (want,)
				break
		elif "stopped" in step:
			stopped = False
			while not stopped and time.time() < deadline:
				done, status = os.waitpid(pid, os.WUNTRACED | os.WNOHANG)
				if done == pid and os.WIFSTOPPED(status):
					stopped = True
				elif done == pid:
					result["error"] = "the command ended instead of stopping"
					break
				else:
					open_ = pump(0.05)
			if not stopped:
				result["error"] = result["error"] or "the command did not stop"
				break
		elif "signal" in step:
			os.kill(pid, getattr(signal, "SIG" + step["signal"]))
		result["times"].append(time.time() - started)

	# the rest of the output, and the end of the command
	deadline = time.time() + 10
	status = None
	while time.time() < deadline:
		if open_:
			open_ = pump(0.05)
		done, st = os.waitpid(pid, os.WNOHANG)
		if done == pid:
			status = st
			result["ended"] = time.time() - started
			break
		if not open_:
			time.sleep(0.02)
	if status is None:
		os.kill(pid, signal.SIGKILL)
		_, status = os.waitpid(pid, 0)
		result["error"] = result["error"] or "the command did not end"
	while open_ and pump(0.05) and select.select([fd], [], [], 0)[0]:
		pass
	try:
		result["modes"]["end"] = mode(fd)
	except termios.error:
		pass
	result["status"] = os.WEXITSTATUS(status) if os.WIFEXITED(status) else -os.WTERMSIG(status)
	result["output"] = output.decode(errors="replace")
	json.dump(result, sys.stdout)
	sys.stdout.write("\n")
#}}}

main()
