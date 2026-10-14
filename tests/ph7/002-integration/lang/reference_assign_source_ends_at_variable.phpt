--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reference assignment's source ends where its variable does: $r =& $a + 1 is ($r =& $a) + 1
--DESCRIPTION--
php's `=&` takes a `variable` on its right, so the bind ends with the
variable and a binary operator after it applies to the bind's value. Here the
operator folded first and the bind was refused as a parse error.
--FILE--
<?php
$a = 1;
$x = $r =& $a + 1;
var_dump($x, $r);
$a = 5;
var_dump($r);

$b = [1];
$y = $s =& $b[0] . "x";
$b[0] = 9;
var_dump($y, $s);

$o = new stdClass;
$o->p = 3;
$z = $t =& $o->p * 2 + 1;
$o->p = 7;
var_dump($z, $t);

$c = 2;
var_dump($u =& $c ** 3, $v =& $c == 2, $w =& $c instanceof stdClass);
$c = 4;
var_dump($u, $v, $w);
?>
--EXPECT--
int(2)
int(1)
int(5)
string(2) "1x"
int(9)
int(7)
int(7)
int(8)
bool(true)
bool(false)
int(4)
int(4)
int(4)
