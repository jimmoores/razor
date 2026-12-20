#!/usr/bin/env node
/*
 *	razor-image.mjs -- make the image that razor-link.js links programs with
 *	Copyright (C) 2026 The Razor developers
 *
 *	usage: node razor-image.mjs -o IMAGE.wasm --cc COMMAND [--object FILE.o]...
 *	           [--lib FILE.a]... [--occam LIBRARY.a]... [--link OPTION]...
 *
 *	The image is everything of a Razor WebAssembly program that is written
 *	in C, linked by the linker of the C compiler into one module: the
 *	run-time system (--object rtsmain.o, --lib libkrocif.a, --lib
 *	libccsp.a) and the parts of the occam libraries that are C (--occam,
 *	for each library that programs are to be able to use).  It exports all
 *	it defines, which is how razor-link.js finds things in it.  "razor
 *	--image" calls this program with the files and options of the
 *	installation.
 *
 *	What goes in:
 *
 *	- places for what the main module of a program defines for the
 *	  run-time system (_occam_start, _wsbytes and the others), which
 *	  razor-link.js fills in;
 *	- the object files and libraries of C code, every member of them;
 *	- of an occam library, the members that tranx86 did not write.  Its
 *	  other members stay where they are: razor-link.js takes them from the
 *	  library when a program needs them.  What they need from the C
 *	  library is kept in the image although nothing in it uses it.
 *
 *	An occam library whose occam code was compiled through C cannot be used
 *	this way: its members would all go in, and two libraries that define
 *	the same name (which libraries that are alternatives to each other do)
 *	could not both.  This program says so and stops.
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
import os from 'node:os';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import RazorLink from './razor-link.js';

const USAGE = `usage: razor-image.mjs -o IMAGE.wasm --cc COMMAND [--object FILE.o]...
           [--lib FILE.a]... [--occam LIBRARY.a]... [--link OPTION]...

  -o IMAGE.wasm     the image to write
  --cc COMMAND      the C compiler of the target, with any options it always
                    needs ("razor --cc")
  --object FILE.o   an object file that goes in (rtsmain.o)
  --lib FILE.a      a library of C code that goes in whole (libkrocif.a,
                    libccsp.a)
  --occam FILE.a    an occam library that programs can use: its C code goes in
  --link OPTION     an option for the link, as the C compiler takes it
`;

/* what the main module of a program defines and the run-time system reads (libkrocif/rts/occam_entry.c) */
const PLACES = `struct occam_label { void *fn; unsigned int lab; };
struct occam_label _occam_start;
unsigned int _wsbytes, _vsbytes, _msbytes;
int _occam_errormode, _occam_tlp_iface;
`;

function fail(message) {
	process.stderr.write('razor-image: ' + message + '\n');
	process.exit(1);
}

function run(command, args) {
	const r = spawnSync(command[0], command.slice(1).concat(args), { stdio: 'inherit' });

	if (r.error) {
		fail('cannot run ' + command[0] + ': ' + r.error.message);
	}
	if (r.status !== 0) {
		fail(command[0] + ' failed');
	}
}

const args = process.argv.slice(2);
const objects = [];
const libs = [];
const occam = [];
const linkopts = [];
let output = null;
let cc = null;

for (let i = 0; i < args.length; i++) {
	const a = args[i];

	if (a === '--help' || a === '-h') {
		process.stdout.write(USAGE);
		process.exit(0);
	}
	if (!['-o', '--cc', '--object', '--lib', '--occam', '--link'].includes(a)) {
		fail('unknown argument ' + a + '\n' + USAGE);
	}
	if (i + 1 >= args.length) {
		fail(a + ' needs a value\n' + USAGE);
	}
	i++;
	if (a === '-o') {
		output = args[i];
	} else if (a === '--cc') {
		cc = args[i].split(/\s+/).filter((s) => s);
	} else if (a === '--object') {
		objects.push(args[i]);
	} else if (a === '--lib') {
		libs.push(args[i]);
	} else if (a === '--occam') {
		occam.push(args[i]);
	} else {
		linkopts.push(args[i]);
	}
}
if (!output || !cc || !cc.length) {
	fail('an output file and the C compiler are needed\n' + USAGE);
}

const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'razor-image-'));

try {
	const cmembers = [];
	const defined = new Set();
	const needed = new Set();
	const viaC = [];

	//{{{  the occam libraries: their C code goes in, and what their occam code needs is noted
	occam.forEach((file, n) => {
		let members;

		try {
			members = RazorLink.archive(path.basename(file), new Uint8Array(fs.readFileSync(file)));
		} catch (e) {
			fail((e instanceof RazorLink.LinkError) ? e.message : ('cannot read ' + file + ': ' + e.message));
		}
		members.forEach((m, k) => {
			if (m.tranx86) {
				m.defined.forEach((s) => defined.add(s));
				m.undefined.forEach((s) => needed.add(s));
			} else {
				const name = path.join(tmp, 'l' + n + '-' + k + '-' + m.name.replace(/[^A-Za-z0-9_.-]/g, '_'));

				fs.writeFileSync(name, m.bytes);
				cmembers.push({ file: name, member: m });
			}
		});
		/* occam code that came through the C compiler looks like C code here: an occam name gives it away */
		if (members.some((m) => !m.tranx86 && m.defined.some((s) => /^O_/.test(s)))) {
			viaC.push(path.basename(file));
		}
	});
	if (viaC.length) {
		fail('the occam code of ' + viaC.join(', ') + ' was compiled through C: an image is for libraries built with ' +
				'"razor --direct" (a build of Razor with RAZOR_WASM_DIRECT=1 in the environment)');
	}
	//}}}
	//{{{  the places for what a main module defines
	fs.writeFileSync(path.join(tmp, 'places.c'), PLACES);
	run(cc, ['-O2', '-c', path.join(tmp, 'places.c'), '-o', path.join(tmp, 'places.o')]);
	//}}}
	//{{{  the link
	const forced = Array.from(needed).filter((s) => !defined.has(s)).sort();

	run(cc, [path.join(tmp, 'places.o')].concat(
		objects,
		['-Wl,--whole-archive'],
		libs,
		['-Wl,--no-whole-archive'],
		cmembers.map((c) => c.file),
		['-lm', '-Wl,--export-all', '-Wl,--no-gc-sections'],
		/* a name that nothing defines is no error here: a program that needs it will not link */
		forced.map((s) => '-Wl,--undefined=' + s),
		linkopts,
		['-o', output]));
	//}}}
} finally {
	fs.rmSync(tmp, { recursive: true, force: true });
}
