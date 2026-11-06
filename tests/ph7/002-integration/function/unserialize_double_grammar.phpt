--TEST--
unserialize() reads a double by php's own grammar, however long its mantissa
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
serialize_precision=100
precision=14
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
// A long mantissa (serialize_precision=100 writes about a hundred digits) reads back whole.
$v = 1e-5;
var_dump(unserialize(serialize($v)) === $v);
var_dump(unserialize("d:8.529000000000000015048907821909675090775407218185526836754222629322086390857293736189603805541992188E-22;"));
// Only php's own number grammar is a double token.
foreach (["d:1.5abc;", "d:0x10;", "d: 1;", "d:1e5;", "d:.5;", "d:5.;", "d:+1.5E+3;", "d:1e;", "d:-.5e-3;",
          "d:INF;", "d:-INF;", "d:inf;", "d:-NAN;", "d:00012;", "d:1_000;"] as $s) {
    echo $s, " => ";
    var_dump(@unserialize($s));
}
foreach (["d:1.5abc;", "a:1:{i:0;d:1x;}", "a:1:{i:0;d:inf;}"] as $s) {
    unserialize($s);
}
?>
--EXPECTF--
bool(true)
float(8.529000000000000015048907821909675090775407218185526836754222629322086390857293736189603805541992188E-22)
d:1.5abc; => bool(false)
d:0x10; => bool(false)
d: 1; => bool(false)
d:1e5; => float(100000)
d:.5; => float(0.5)
d:5.; => float(5)
d:+1.5E+3; => float(1500)
d:1e; => bool(false)
d:-.5e-3; => float(-0.0005000000000000000104083408558608425664715468883514404296875)
d:INF; => float(INF)
d:-INF; => float(-INF)
d:inf; => bool(false)
d:-NAN; => bool(false)
d:00012; => float(12)
d:1_000; => bool(false)

Warning: unserialize(): Error at offset 0 of 9 bytes in %s on line %d

Warning: unserialize(): Error at offset 9 of 15 bytes in %s on line %d

Warning: unserialize(): Error at offset 9 of 16 bytes in %s on line %d
