--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference generator's return is read as a value, not fetched for a reference
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* a by-reference generator's `&` is its yields' alone: its return value is
 * read like any other, a constant's element included */
const A = [5, 6];
function &g() { $a = 1; yield $a; return A[1]; }
$x = g();
foreach ($x as &$v) { echo $v, "\n"; }
unset($v);
echo $x->getReturn(), "\n";
/* ...and an undefined variable it returns is a read, which warns */
function &h() { return $u; yield 1; }
$y = h();
foreach ($y as $w);
var_dump($y->getReturn());
--EXPECTF--
1
6

Warning: Undefined variable $u in %s on line %d
NULL
