--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference return is coerced to its return type in the variable it names
--FILE--
<?php
function &asString(array &$box): string {
    return $box['n'];
}
$box = ['n' => 42];
$r = &asString($box);
var_dump($r, $box['n']);
function &asFloat(int &$v): float {
    return $v;
}
$i = 7;
var_dump(asFloat($i), $i);
function byValue(&$v): string {
    return $v;
}
$j = 9;
var_dump(byValue($j), $j);
--EXPECT--
string(2) "42"
string(2) "42"
float(7)
float(7)
string(1) "9"
int(9)
