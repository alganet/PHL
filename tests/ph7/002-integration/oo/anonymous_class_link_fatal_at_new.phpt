--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An anonymous class's link fatal is raised where its new runs, not when the file compiles
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
interface I { function m(int $a); }
echo "start\n";
$f = fn() => new class implements I { function m(string $a) {} };
echo "mid\n";
try { $f(); } catch (Throwable $e) { echo "caught\n"; }
echo "end\n";
--EXPECTF--
start
mid

Fatal error: Declaration of I@anonymous::m(string $a) must be compatible with I::m(int $a) in %s on line 4
Stack trace:
#0 %s(6): {closure:%s:4}()
#1 {main}
