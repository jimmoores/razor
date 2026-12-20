#!/usr/bin/env node
/*
 *	razor-link.mjs -- link a Razor WebAssembly program without the linker of
 *	the C compiler
 *	Copyright (C) 2026 The Razor developers
 *
 *	usage: node razor-link.mjs --image IMAGE.wasm -o PROG.wasm [-l LIBRARY.a]... OBJECT...
 *
 *	The object files have to be those that "tranx86 --wasm-object" writes
 *	("razor --direct"), and so do the occam members of the libraries; the
 *	image is what "razor --image" makes.  razor-link.js says how it is done.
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
import RazorLink from './razor-link.js';

const USAGE = `usage: razor-link.mjs --image IMAGE.wasm -o PROG.wasm [-l LIBRARY.a]... OBJECT...

  --image IMAGE.wasm   the run-time system, as "razor --image" makes it
  -o PROG.wasm         the program to write
  -l LIBRARY.a         a library to take members from (in this order)
  OBJECT               an object file that "razor --direct -c" wrote
`;

function fail(message) {
	process.stderr.write('razor-link: ' + message + '\n');
	process.exit(1);
}

function read(file) {
	try {
		return new Uint8Array(fs.readFileSync(file));
	} catch (e) {
		return fail('cannot read ' + file + ': ' + e.message);
	}
}

const args = process.argv.slice(2);
const objects = [];
const libraries = [];
let image = null;
let output = null;

for (let i = 0; i < args.length; i++) {
	const a = args[i];

	if (a === '--help' || a === '-h') {
		process.stdout.write(USAGE);
		process.exit(0);
	} else if (a === '--image' || a === '-o' || a === '-l') {
		if (i + 1 >= args.length) {
			fail(a + ' needs a file name\n' + USAGE);
		}
		i++;
		if (a === '--image') {
			image = args[i];
		} else if (a === '-o') {
			output = args[i];
		} else {
			libraries.push(args[i]);
		}
	} else if (a.startsWith('-')) {
		fail('unknown option ' + a + '\n' + USAGE);
	} else {
		objects.push(a);
	}
}
if (!image || !output || !objects.length) {
	fail('an image, an output file and at least one object file are needed\n' + USAGE);
}
try {
	const program = RazorLink.link(read(image), objects.map((f) => ({ name: path.basename(f), bytes: read(f) })),
		{ libraries: libraries.map((f) => ({ name: path.basename(f), bytes: read(f) })) });

	fs.writeFileSync(output, program);
} catch (e) {
	if (e instanceof RazorLink.LinkError) {
		fail(e.message);
	}
	throw e;
}
