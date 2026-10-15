--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference destructuring of a call result that is no reference notices and reads
--DESCRIPTION--
php compiles `[&$a] = f();`. Each by-reference level fetched out of a value
that is no reference raises "Attempting to set reference to non referenceable
value" and reads instead (a missing key warns), so the target gets a copy.
A function returning by reference is bound into silently.
--FILE--
<?php
set_error_handler(function ($no, $msg, $file, $line) { echo "[$no] $msg (line $line)\n"; return true; });
function arr() { return [5, [6], "k" => [7]]; }
function &byref() { static $a = [1, [2], "k" => [3]]; return $a; }

[&$a, $b] = arr();
var_dump($a, $b);
[, [&$c]] = arr();
var_dump($c);
["k" => [&$d]] = arr();
var_dump($d);
[&$e] = (fn() => [])();
var_dump($e);

[0 => &$x, 1 => [&$y], "k" => [&$z]] = byref();
$x = 10; $y = 20; $z = 30;
var_dump(byref());
--EXPECT--
[8] Attempting to set reference to non referenceable value (line 6)
int(5)
array(1) {
  [0]=>
  int(6)
}
[8] Attempting to set reference to non referenceable value (line 8)
[8] Attempting to set reference to non referenceable value (line 8)
int(6)
[8] Attempting to set reference to non referenceable value (line 10)
[8] Attempting to set reference to non referenceable value (line 10)
int(7)
[8] Attempting to set reference to non referenceable value (line 12)
[2] Undefined array key 0 (line 12)
NULL
array(3) {
  [0]=>
  &int(10)
  [1]=>
  array(1) {
    [0]=>
    &int(20)
  }
  ["k"]=>
  array(1) {
    [0]=>
    &int(30)
  }
}
