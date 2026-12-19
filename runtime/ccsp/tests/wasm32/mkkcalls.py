#!/usr/bin/env python3
#
#	mkkcalls.py -- writes C declarations of the kernel calls for WebAssembly
#	from the kernel table (kitable.h), for the kernel's own tests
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

# The table says how many inputs a kernel call has, and the code that
# tranx86 generates for WebAssembly calls every kernel call as a C function
# with that many leading arguments.  The declarations written here are
# made from the table alone, not from the kernel's source, and with
# KCALLS_TABLE defined there is also a function that calls every one of
# them.  A program that is compiled with that and linked with the kernel
# proves that each call exists under its name in the table and takes the
# arguments the table says: the linker compares the arguments of a
# function with those of its calls (and only of its calls: taking the
# address of a function is not enough).
#
# usage: mkkcalls.py KITABLE.H OUTPUT.H

import re, sys

def main (args):
	if len (args) != 2:
		sys.stderr.write ("usage: mkkcalls.py KITABLE.H OUTPUT.H\n")
		sys.exit (1)

	text = open (args[0]).read ()
	rows = re.findall (r'\.entrypoint\s*=\s*"(\w+)"\s*,\s*\.input\s*=\s*(\d+)\s*,\s*\.output\s*=\s*(\d+)', text)
	if len (rows) == 0:
		sys.stderr.write ("mkkcalls.py: no kernel table found in %s\n" % args[0])
		sys.exit (1)

	calls = [(name, int (inputs), int (outputs)) for (name, inputs, outputs) in rows if name[:2] in ("X_", "Y_")]
	others = [name for (name, inputs, outputs) in rows if name[:2] not in ("X_", "Y_")]

	out = open (args[1], "w")
	out.write ("/* written by mkkcalls.py from the kernel table: do not edit */\n\n")
	out.write ("#ifndef KCALLS_H\n#define KCALLS_H\n\n")
	out.write ("#define KCALLS_COUNT %d\n\n" % len (calls))
	for (name, inputs, outputs) in calls:
		out.write ("extern ccsp_kdisp_t kernel_%s (%ssched_t *, word *, word);\n" % (name, "word, " * inputs))
	out.write ("\n#ifdef KCALLS_TABLE\n")
	out.write ("/* every kernel call, to have each of them linked */\n")
	out.write ("static const struct {\n\tconst char *name;\n\tint inputs;\n\tint outputs;\n\tvoid (*address) (void);\n} kcalls[KCALLS_COUNT] = {\n")
	for (name, inputs, outputs) in calls:
		out.write ("\t{ \"%s\", %d, %d, (void (*) (void)) kernel_%s },\n" % (name, inputs, outputs, name))
	out.write ("};\n\n")
	out.write ("/* a call of each of them, for the linker to compare the arguments; this is\n * not meant to be executed */\n")
	out.write ("static ccsp_kdisp_t kcalls_call (int n, sched_t *sched, word *Wptr)\n{\n\tswitch (n) {\n")
	for (n, (name, inputs, outputs)) in enumerate (calls):
		out.write ("\tcase %d:\n\t\treturn kernel_%s (%ssched, Wptr, 0);\n" % (n, name, "0, " * inputs))
	out.write ("\t}\n\n\treturn K_DISP_HOST;\n}\n\n")
	out.write ("/* the rows of the table that are not kernel calls: nothing defines them\n * for WebAssembly, and the address of an undefined weak function is null */\n")
	out.write ("#define KCALLS_OTHER_COUNT %d\n" % len (others))
	for name in others:
		out.write ("extern void kernel_%s (void) __attribute__ ((weak));\n" % name)
	out.write ("static const struct {\n\tconst char *name;\n\tvoid (*address) (void);\n} kcalls_other[KCALLS_OTHER_COUNT] = {\n")
	for name in others:
		out.write ("\t{ \"%s\", kernel_%s },\n" % (name, name))
	out.write ("};\n")
	out.write ("#endif /* KCALLS_TABLE */\n\n")
	out.write ("#endif /* !KCALLS_H */\n")
	out.close ()

if __name__ == "__main__":
	main (sys.argv[1:])
