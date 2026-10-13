--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Each call-site TypeError in an uncaught chain finishes its sentence with "and defined"
--DESCRIPTION--
The rewrite applies to every exception the chain prints, and only to the two
exact classes whose message says ", called in": a subclass of TypeError keeps
its message as written, and an ArgumentCountError that names no call site
("Too few arguments ... passed in") has nothing to finish.
--INI--
display_errors=1
log_errors=0
--FILE--
<?php
class UcdMine extends TypeError {}
function ucdF(int $x) {}
function ucdG($a, $b) {}
try {
    ucdG(1);
} catch (ArgumentCountError $first) {
    try {
        ucdF("a");
    } catch (TypeError $e) {
        throw new LogicException("outer", 0, new UcdMine("mine, called in nowhere", 0, $e));
    }
}
?>
--EXPECTF--

Fatal error: Uncaught TypeError: ucdF(): Argument #1 ($x) must be of type int, string given, called in %s on line 9 and defined in %s:3
Stack trace:
#0 %s(9): ucdF()
#1 {main}

Next UcdMine: mine, called in nowhere in %s:11
Stack trace:
#0 {main}

Next LogicException: outer in %s:11
Stack trace:
#0 {main}
  thrown in %s on line 11
