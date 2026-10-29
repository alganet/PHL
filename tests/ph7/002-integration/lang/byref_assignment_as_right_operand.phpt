--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference assignment is a whole operand to the right of a binary operator
--FILE--
<?php
$a = 6; $b = 3; $c = 5;
$o = new stdClass; $x = [0];
var_dump($a & $s =& $b);
var_dump($a + $b * $t =& $c);
var_dump($a . $u =& $b . "z");
var_dump($a == $v =& $b + 1);
var_dump($a & $o->p =& $b, $a & $x[0] =& $c);
$b = 40; $c = 50;
var_dump($s, $t, $u, $v, $o->p, $x[0]);
--EXPECT--
int(2)
int(21)
string(3) "63z"
bool(false)
int(2)
int(4)
int(40)
int(50)
int(40)
int(40)
int(40)
int(50)
