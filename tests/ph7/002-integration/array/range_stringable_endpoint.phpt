--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
range() takes a Stringable endpoint as a string
--FILE--
<?php
set_error_handler(function ($n, $s) { echo "W[$n]: $s\n"; return true; });
$s = new class { function __toString() { return "3"; } }; $l = new class { function __toString() { return "c"; } };
foreach ([fn() => range(1, $s), fn() => range($s, 1), fn() => range("a", $l), fn() => range(1, new stdClass), fn() => range(1, 2, $s), fn() => range(1, [2])] as $k => $f) { try { echo $k, ": ", json_encode($f()), "\n"; } catch (Throwable $e) { echo $k, ": ", get_class($e), ": ", $e->getMessage(), "\n"; } }
$t = new class { function __toString(): string { throw new Exception("ts"); } };
try { range(1, $t); } catch (Exception $e) { echo $e->getMessage(), "\n"; }
$n = new class { function __toString() { return "x"; } };
var_dump(range("a", $n) === range("a", "x"));
$v = new class { function __toString() { return "2.5"; } };
var_dump(range(1, $v));
--EXPECT--
0: [1,2,3]
1: [3,2,1]
2: ["a","b","c"]
3: 3: TypeError: range(): Argument #2 ($end) must be of type string|int|float, stdClass given
4: 4: TypeError: range(): Argument #3 ($step) must be of type int|float, class@anonymous given
5: 5: TypeError: range(): Argument #2 ($end) must be of type string|int|float, array given
ts
bool(true)
array(2) {
  [0]=>
  float(1)
  [1]=>
  float(2)
}
