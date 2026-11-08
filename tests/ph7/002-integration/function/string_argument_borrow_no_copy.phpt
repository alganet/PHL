--TEST--
A builtin reading a long string argument does not copy it, and a borrowed string still sees its owner's later writes
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
memory_limit=256M
--FILE--
<?php
$big = str_repeat('x', 4 << 20);
$big .= 'y';
$before = memory_get_peak_usage();
for ($i = 0; $i < 3; $i++) {
    $n = strlen($big) + strpos($big, 'y') + (int)str_contains($big, 'xy') + crc32($big) % 2;
}
$grew = memory_get_peak_usage() - $before;
var_dump($n > 0, $grew < (1 << 20));
// the owner changing after a borrow is still seen right
$s = str_repeat('ab', 1000);
$t = $s;
$s .= 'tail';
var_dump(strlen($s), strlen($t), substr($s, -6), substr($t, -4));
$u = 'short';
var_dump(str_pad($u, 8, '.'), strtoupper($u), $u);
$arr = [str_repeat('q', 100)];
var_dump(strlen($arr[0]), md5($arr[0]) === md5(str_repeat('q', 100)));
--EXPECT--
bool(true)
bool(true)
int(2004)
int(2000)
string(6) "abtail"
string(4) "abab"
string(8) "short..."
string(5) "SHORT"
string(5) "short"
int(100)
bool(true)
