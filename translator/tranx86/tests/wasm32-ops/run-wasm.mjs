/*
 *	run-wasm.mjs -- runs a WASI command under node: used by run-tests.sh
 *	for the unit tests of occam_wasm_ops.h compiled for wasm32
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
 */

/*
 *	usage: node run-wasm.mjs PROGRAM.wasm [arguments of the program]
 *
 *	The program gets its arguments, the environment and the standard
 *	streams, and no files.  The exit status is the program's.
 */

import { readFile } from 'node:fs/promises';
import { WASI } from 'node:wasi';
import { argv, env, exit } from 'node:process';

if (argv.length < 3) {
	console.error ('usage: node run-wasm.mjs PROGRAM.wasm [arguments]');
	exit (2);
}

const wasi = new WASI ({ version: 'preview1', args: argv.slice (2), env, returnOnExit: true });
const program = await WebAssembly.compile (await readFile (argv[2]));
const instance = await WebAssembly.instantiate (program, wasi.getImportObject ());

exit (wasi.start (instance));
