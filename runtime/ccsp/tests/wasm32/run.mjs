#!/usr/bin/env node
/*
 *	run.mjs -- run one case of the kernel's tests for WebAssembly under
 *	node, and compare what the program does with what the case expects
 *	Copyright (C) 2026 The Razor developers
 *
 *	usage: node run.mjs PROGRAM FILE.case
 *	       node run.mjs --exec PROGRAM [ARGUMENT]...
 *
 *	The first form is what `make check' runs for each case; its exit
 *	status is 0 when the case passes, 1 when it fails and 99 when it
 *	could not be run.  The second form runs PROGRAM, a WASI command, with
 *	the standard input, output and error of this process and ends with
 *	its exit status (134 when it traps).  The first form starts the
 *	second in a process of its own, so that a program that does not end
 *	can be stopped.
 *
 *	A case file is text:
 *
 *		# a comment
 *		args: NAME ...		the arguments of the program
 *		status: N		its exit status (0 when not given)
 *		timeout: SECONDS	how long it may run (60)
 *		stdout:			what it writes to standard output, a
 *		| some text		line of the file for each line: either
 *		~ a regular expression	the text of the line, or an expression
 *					that matches the whole line
 *		stderr:			the same for standard error
 *
 *	This program is free software; you can redistribute it and/or modify
 *	it under the terms of the GNU General Public License as published by
 *	the Free Software Foundation; either version 2 of the License, or
 *	(at your option) any later version.
 *
 *	This program is distributed in the hope that it will be useful,
 *	but WITHOUT ANY WARRANTY; without even the implied warranty of
 *	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *	GNU General Public License for more details.
 *
 *	You should have received a copy of the GNU General Public License
 *	along with this program; if not, write to the Free Software
 *	Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 */

import fs from 'node:fs';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

//{{{  constants
const USAGE = 'usage: run.mjs PROGRAM FILE.case\n       run.mjs --exec PROGRAM [ARGUMENT]...\n';

/* the exit statuses that `make check' understands */
const STATUS_PASS = 0, STATUS_FAIL = 1, STATUS_ERROR = 99;
/* the exit status of a program that traps (that of abort () on other systems) */
const STATUS_TRAP = 134;

const DEFAULT_TIMEOUT = 60;
//}}}

//{{{  async function execProgram (file, args)
/*
 *	runs the WASI command in FILE; returns its exit status
 */
async function execProgram (file, args)
{
	/* node warns once that its WASI is experimental; that is not output of the program */
	const emitWarning = process.emitWarning;

	process.emitWarning = function (warning, ...rest) {
		const type = (typeof rest[0] === 'object' && rest[0] !== null) ? rest[0].type : rest[0];

		if (type === 'ExperimentalWarning') {
			return;
		}
		emitWarning.call (process, warning, ...rest);
	};

	const { WASI } = await import ('node:wasi');
	const wasi = new WASI ({ version: 'preview1', args: [path.basename (file), ...args], env: {}, returnOnExit: true });
	const module = await WebAssembly.compile (fs.readFileSync (file));
	const instance = await WebAssembly.instantiate (module, wasi.getImportObject ());

	try {
		return wasi.start (instance);
	} catch (e) {
		process.stderr.write (`trap: ${e.message}\n`);
		return STATUS_TRAP;
	}
}
//}}}
//{{{  function parseCase (text, name)
/*
 *	returns { args, status, timeout, stdout, stderr }; the last two are
 *	lists of { text, pattern }, pattern being null for a line of plain text
 */
function parseCase (text, name)
{
	const result = { args: [], status: 0, timeout: DEFAULT_TIMEOUT, stdout: [], stderr: [] };
	const lines = text.split ('\n');
	let section = null;

	if (lines[lines.length - 1] === '') {
		lines.pop ();
	}
	lines.forEach ((line, i) => {
		const where = `${name}:${i + 1}`;
		let m;

		if (line === '' || line[0] === '#') {
			return;
		}
		if ((line[0] === '|' || line[0] === '~') && (line.length === 1 || line[1] === ' ')) {
			const body = line.slice (2);

			if (section === null) {
				throw new Error (`${where}: a line of output before "stdout:" or "stderr:"`);
			}
			section.push ({ text: body, pattern: (line[0] === '~') ? new RegExp (`^(?:${body})$`) : null });
			return;
		}
		if ((m = /^([a-z]+):\s*(.*?)\s*$/.exec (line)) === null) {
			throw new Error (`${where}: not understood: ${line}`);
		}
		section = null;
		switch (m[1]) {
		case 'args':
			result.args = (m[2] === '') ? [] : m[2].split (/\s+/);
			break;
		case 'status':
		case 'timeout':
			if (!/^[0-9]+$/.test (m[2])) {
				throw new Error (`${where}: "${m[1]}:" wants a number`);
			}
			result[m[1]] = Number (m[2]);
			break;
		case 'stdout':
		case 'stderr':
			if (m[2] !== '') {
				throw new Error (`${where}: the output follows "${m[1]}:" on lines of its own`);
			}
			section = result[m[1]];
			break;
		default:
			throw new Error (`${where}: not understood: ${line}`);
		}
	});

	return result;
}
//}}}
//{{{  function compareOutput (what, expected, text, report)
/*
 *	compares the output TEXT with the EXPECTED lines; adds what differs
 *	to REPORT and returns whether nothing does
 */
function compareOutput (what, expected, text, report)
{
	const lines = text.split ('\n');
	let same = true;

	if (lines[lines.length - 1] === '') {
		lines.pop ();
	}
	for (let i = 0; i < Math.max (lines.length, expected.length) && same; i++) {
		const want = expected[i], got = lines[i];

		if (want === undefined) {
			report.push (`${what}: line ${i + 1} is not expected: ${got}`);
			same = false;
		} else if (got === undefined) {
			report.push (`${what}: ends before line ${i + 1}: ${want.text}`);
			same = false;
		} else if ((want.pattern === null) ? (got !== want.text) : !want.pattern.test (got)) {
			report.push (`${what}: line ${i + 1} differs`, `    expected${(want.pattern === null) ? '' : ' (pattern)'}: ${want.text}`, `    got: ${got}`);
			same = false;
		}
	}
	if (!same) {
		report.push (`${what} was:`, ...lines.map ((line) => `    ${line}`));
	}

	return same;
}
//}}}
//{{{  function runCase (program, file)
/*
 *	returns the exit status of this process
 */
function runCase (program, file)
{
	const report = [];
	let expect;

	try {
		expect = parseCase (fs.readFileSync (file, 'utf8'), file);
	} catch (e) {
		process.stderr.write (`run.mjs: ${e.message}\n`);
		return STATUS_ERROR;
	}

	const child = spawnSync (process.execPath, [fileURLToPath (import.meta.url), '--exec', program, ...expect.args], {
		stdio: ['ignore', 'pipe', 'pipe'],
		encoding: 'utf8',
		timeout: expect.timeout * 1000,
		killSignal: 'SIGKILL',
		maxBuffer: 64 * 1024 * 1024
	});

	if (child.error !== undefined && child.error.code !== 'ETIMEDOUT') {
		process.stderr.write (`run.mjs: ${program}: ${child.error.message}\n`);
		return STATUS_ERROR;
	}

	let pass = true;

	if (child.error !== undefined) {
		report.push (`the program was stopped after ${expect.timeout} seconds`);
		pass = false;
	} else if (child.status === null) {
		report.push (`the program was ended by ${child.signal}`);
		pass = false;
	} else if (child.status !== expect.status) {
		report.push (`exit status: expected ${expect.status}, got ${child.status}`);
		pass = false;
	}
	if (!compareOutput ('standard output', expect.stdout, child.stdout, report)) {
		pass = false;
	}
	if (!compareOutput ('standard error', expect.stderr, child.stderr, report)) {
		pass = false;
	}

	const title = [path.basename (program), ...expect.args].join (' ');

	if (pass) {
		process.stdout.write (`${title}: as expected (exit status ${child.status}, ${expect.stdout.length} + ${expect.stderr.length} lines)\n`);
	} else {
		process.stdout.write (`${title}: NOT as expected\n${report.join ('\n')}\n`);
	}

	return pass ? STATUS_PASS : STATUS_FAIL;
}
//}}}

//{{{  main program
const argv = process.argv.slice (2);

if (argv[0] === '--exec' && argv.length >= 2) {
	try {
		process.exitCode = await execProgram (argv[1], argv.slice (2));
	} catch (e) {
		process.stderr.write (`run.mjs: ${argv[1]}: ${e.message}\n`);
		process.exitCode = STATUS_ERROR;
	}
} else if (argv.length === 2 && !argv[0].startsWith ('-')) {
	process.exitCode = runCase (argv[0], argv[1]);
} else {
	process.stderr.write (USAGE);
	process.exitCode = STATUS_ERROR;
}
//}}}
