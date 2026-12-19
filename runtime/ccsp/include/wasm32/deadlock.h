/*
 *	Architecture dependent parts of deadlock detection (WebAssembly version)
 *	Copyright (C) 2000-2004 Fred Barnes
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

#ifndef WASM32_DEADLOCK_H
#define WASM32_DEADLOCK_H

/*
 * The other architectures define here how to recognise and execute the
 * debugging code that the translator plants in front of each blocking
 * point, which is how they list the blocked processes of a deadlocked
 * program.  A WebAssembly module cannot read or execute its own code, so
 * there is nothing to define: deadlock is reported without the list.
 */

#endif	/* !WASM32_DEADLOCK_H */

