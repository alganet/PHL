--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An array literal unpacks each spread as it is reached
--FILE--
<?php
function g() { echo "gen start\n"; yield 1; yield "k" => 2; echo "gen end\n"; }
function f() { echo "f\n"; return 3; }
function bad() { yield 1.5 => 1; }
var_dump([...g(), f()]);
var_dump([f(), ...new ArrayIterator(['a' => 1, 2]), ...[9]]);
try { var_dump([f(), ...5, f()]); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), " @", $e->getLine(), "\n"; }
try {
    var_dump([
        f(),
        ...bad(),
        f(),
    ]);
} catch (Error $e) { echo $e->getMessage(), " @", $e->getLine(), "\n"; }
const C = [...[1, 2]];
var_dump(C);
class K { const D = [...[3]]; }
var_dump(K::D);
function inner() {
    $before = 1;
    try {
        $n = null; $x = [1, ...$n, 3];
        echo "not here\n";
    } catch (Error $e) {
        echo "caught: ", $e->getMessage(), "\n";
    }
    try {
        $y = [...(function () { yield new stdClass => 1; })()];
    } catch (Error $e) {
        echo "caught: ", $e->getMessage(), "\n";
    }
    return $before;
}
var_dump(inner());
foreach ([1, 2] as $i) {
    try { $z = [$i, ...$i]; } catch (Error $e) { echo "loop $i: ", $e->getMessage(), "\n"; }
}
echo "end\n";
--EXPECT--
gen start
gen end
f
array(3) {
  [0]=>
  int(1)
  ["k"]=>
  int(2)
  [1]=>
  int(3)
}
f
array(4) {
  [0]=>
  int(3)
  ["a"]=>
  int(1)
  [1]=>
  int(2)
  [2]=>
  int(9)
}
f
Error: Only arrays and Traversables can be unpacked, int given @7
f
Keys must be of type int|string during array unpacking @11
array(2) {
  [0]=>
  int(1)
  [1]=>
  int(2)
}
array(1) {
  [0]=>
  int(3)
}
caught: Only arrays and Traversables can be unpacked, null given
caught: Keys must be of type int|string during array unpacking
int(1)
loop 1: Only arrays and Traversables can be unpacked, int given
loop 2: Only arrays and Traversables can be unpacked, int given
end
