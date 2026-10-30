--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A commutative operator names its operands in the order php holds them
--FILE--
<?php
$o = new stdClass; $r = fopen("php://memory", "r"); $i = 1; $a = [1]; $s = "x";
function f() { return 1; }
$cases = [
    '1 & $o' => fn() => 1 & $o, '$i & $o' => fn() => $i & $o, '$o & 1' => fn() => $o & 1,
    '"a" | $o' => fn() => "a" | $o, '$s | $o' => fn() => $s | $o, '1 ^ $o' => fn() => 1 ^ $o,
    '$o & $r' => fn() => $o & $r, '$r & $o' => fn() => $r & $o, '$i & $r' => fn() => $i & $r,
    '$a & $o' => fn() => $a & $o, '[1] & $o' => fn() => [1] & $o, 'f() & $o' => fn() => f() & $o,
    '($i + 1) & $o' => fn() => ($i + 1) & $o, '$o & f()' => fn() => $o & f(),
    '2 * $o' => fn() => 2 * $o, '$i * $o' => fn() => $i * $o, '2 * $a' => fn() => 2 * $a,
    '$a * 2' => fn() => $a * 2, 'f() * $o' => fn() => f() * $o, '-1 & $o' => fn() => -1 & $o,
    '1 + $o' => fn() => 1 + $o, 'null & $o' => fn() => null & $o,
];
foreach ($cases as $src => $f) {
    try { $f(); echo "$src: ok\n"; } catch (TypeError $e) { echo "$src: ", $e->getMessage(), "\n"; }
}
--EXPECT--
1 & $o: Unsupported operand types: stdClass & int
$i & $o: Unsupported operand types: int & stdClass
$o & 1: Unsupported operand types: stdClass & int
"a" | $o: Unsupported operand types: stdClass | string
$s | $o: Unsupported operand types: string | stdClass
1 ^ $o: Unsupported operand types: stdClass ^ int
$o & $r: Unsupported operand types: stdClass & resource
$r & $o: Unsupported operand types: resource & stdClass
$i & $r: Unsupported operand types: int & resource
$a & $o: Unsupported operand types: array & stdClass
[1] & $o: Unsupported operand types: stdClass & array
f() & $o: Unsupported operand types: stdClass & int
($i + 1) & $o: Unsupported operand types: stdClass & int
$o & f(): Unsupported operand types: stdClass & int
2 * $o: Unsupported operand types: stdClass * int
$i * $o: Unsupported operand types: int * stdClass
2 * $a: Unsupported operand types: array * int
$a * 2: Unsupported operand types: array * int
f() * $o: Unsupported operand types: stdClass * int
-1 & $o: Unsupported operand types: stdClass & int
1 + $o: Unsupported operand types: int + stdClass
null & $o: Unsupported operand types: stdClass & null
