--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An uncaught TypeError raised at a call site finishes its sentence with "and defined"
--DESCRIPTION--
php prints an uncaught exception as its __toString does, and that has one
message rewrite: a TypeError or ArgumentCountError -- those exact classes --
whose message says ", called in F on line N" is finished with " and defined",
so the location after it reads as where the function was defined.
--INI--
display_errors=1
log_errors=0
--FILE--
<?php
function uteF(int $x) {}
uteF("a");
?>
--EXPECTF--

Fatal error: Uncaught TypeError: uteF(): Argument #1 ($x) must be of type int, string given, called in %s on line 3 and defined in %s:2
Stack trace:
#0 %s(3): uteF()
#1 {main}
  thrown in %s on line 2
