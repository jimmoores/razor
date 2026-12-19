--
--	webterm.inc -- types and constants of the webterm module
--	Copyright (C) 2026 The Razor developers
--
--	This library is free software; you can redistribute it and/or
--	modify it under the terms of the GNU Lesser General Public
--	License as published by the Free Software Foundation, either
--	version 2 of the License, or (at your option) any later version.
--
--	This library is distributed in the hope that it will be useful,
--	but WITHOUT ANY WARRANTY; without even the implied warranty of
--	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
--	Lesser General Public License for more details.
--
--	You should have received a copy of the GNU Lesser General Public
--	License along with this library.  If not, see
--	<http://www.gnu.org/licenses/>.
--

--** @module webterm

--{{{  DATA TYPE TERMINAL
--* A terminal in the page.
DATA TYPE TERMINAL IS INT:
--* The terminal that the page starts with: the one that the keyboard,
-- screen and error channels of the program are connected to.
VAL TERMINAL TERMINAL.DEFAULT IS 0:
--* No terminal: what [@ref webterm.open] gives when it cannot make one.
VAL TERMINAL TERMINAL.NULL IS -1:
--}}}
