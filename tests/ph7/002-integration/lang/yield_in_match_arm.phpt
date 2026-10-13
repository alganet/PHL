--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A yield written in a match() arm makes its function a generator, and the arm takes the sent value
--FILE--
<?php
function g($k) {
    $r = match($k) { 1 => yield 5, 2 => yield 'a' => 6, default => 0 };
    echo "r=", var_export($r, true), "\n";
    $s = match(true) { default => (yield 7) + 1 };
    echo "s=$s\n";
    return 9;
}
foreach ([1, 2, 3] as $k) {
    $gen = g($k);
    var_dump($gen instanceof Generator);
    foreach ($gen as $kk => $v) echo "$kk => $v\n";
    echo "ret=", $gen->getReturn(), "\n";
}
$gen = g(1);
echo $gen->current(), "\n";
echo $gen->send('X'), "\n";
$gen->send(41);
echo "ret=", $gen->getReturn(), "\n";
function h() { return match(1) { 1 => yield from [1, 2], }; }
foreach (h() as $v) echo $v, "\n";
?>
--EXPECT--
bool(true)
0 => 5
r=NULL
1 => 7
s=1
ret=9
bool(true)
a => 6
r=NULL
0 => 7
s=1
ret=9
bool(true)
r=0
0 => 7
s=1
ret=9
5
r='X'
7
s=42
ret=9
1
2
