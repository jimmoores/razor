/*
 *	wasi-run.mjs -- run a WebAssembly module as a plain WASI command
 *	Copyright (C) 2026 The Razor developers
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
 *
 *	usage: node wasi-run.mjs [--realtime-us N] PROG.wasm [ARGUMENT]...
 *
 *	Runs the module's _start with node's own WASI implementation: the
 *	Razor host is not involved, so this shows that a program needs
 *	nothing but WASI.  The exit status of the module becomes the exit
 *	status of node.
 *
 *	With --realtime-us the real-time clock that the module sees starts
 *	at N microseconds instead of the time of day (and runs on from
 *	there).  A program's timer starts from the low 32 bits of that
 *	clock, so a test can put it just short of where it wraps round.
 */
import fs from 'node:fs';
import { WASI } from 'node:wasi';

const argv = process.argv.slice(2);
let realtime = null;

if (argv[0] === '--realtime-us') {
	realtime = BigInt(argv[1]);
	argv.splice(0, 2);
}

const [file, ...args] = argv;
const wasi = new WASI({
	version: 'preview1',
	args: [file.replace(/\.wasm$/, ''), ...args],
	env: {},
	preopens: { '.': '.' },
	returnOnExit: true
});
const imports = wasi.getImportObject();
let instance = null;

if (realtime !== null) {
	const real = imports.wasi_snapshot_preview1.clock_time_get;
	const began = process.hrtime.bigint();

	imports.wasi_snapshot_preview1 = {
		...imports.wasi_snapshot_preview1,
		clock_time_get: (id, precision, result) => {
			if (id !== 0) {
				return real(id, precision, result);
			}
			new DataView(instance.exports.memory.buffer).setBigUint64(result, realtime * 1000n + (process.hrtime.bigint() - began), true);
			return 0;
		}
	};
}
instance = new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(file)), imports);
process.exitCode = wasi.start(instance);
