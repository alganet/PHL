--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The left side of |> is a value a by-reference parameter refuses
--DESCRIPTION--
php 8.5 sends the piped operand as a VALUE whatever it is written as -- a
variable, a property, an element, a call result -- so a by-reference parameter
on the right refuses it with "could not be passed by reference" and nothing is
modified.
--FILE--
<?php
function bump(&$x) { $x++; return $x; }
function make() { return 1; }
function dbl($x) { return $x * 2; }
$a = 1;
$o = new stdClass; $o->p = [2, 1];
$arr = [5];
$cases = [
    'variable'  => function () use (&$a) { return $a |> bump(...); },
    'string'    => function () use (&$a) { return $a |> 'bump'; },
    'property'  => function () use ($o) { return $o->p |> sort(...); },
    'element'   => function () use (&$arr) { return $arr[0] |> bump(...); },
    'call'      => function () { return make() |> bump(...); },
    'closure'   => function () { return 1 |> (fn&(&$x) => $x); },
    'chained'   => function () { return 1 |> (fn($x) => $x) |> bump(...); },
];
foreach ($cases as $name => $case) {
    try {
        var_dump($case());
    } catch (Error $e) {
        echo $name, ': ', str_replace(__FILE__, 'F', $e->getMessage()), "\n";
    }
}
var_dump($a, $o->p, $arr);
echo 3 |> dbl(...) |> (fn($x) => $x + 1) |> strval(...), "\n";
--EXPECT--
variable: bump(): Argument #1 ($x) could not be passed by reference
string: bump(): Argument #1 ($x) could not be passed by reference
property: sort(): Argument #1 ($array) could not be passed by reference
element: bump(): Argument #1 ($x) could not be passed by reference
call: bump(): Argument #1 ($x) could not be passed by reference
closure: {closure:{closure:F:14}:14}(): Argument #1 ($x) could not be passed by reference
chained: bump(): Argument #1 ($x) could not be passed by reference
int(1)
array(2) {
  [0]=>
  int(2)
  [1]=>
  int(1)
}
array(1) {
  [0]=>
  int(5)
}
7
