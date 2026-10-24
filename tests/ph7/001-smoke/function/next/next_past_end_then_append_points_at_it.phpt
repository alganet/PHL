--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A pointer walked off either end of an array points at the next element appended
--FILE--
<?php
$pwt_a = [1, 2];
next($pwt_a);
var_dump(next($pwt_a));
$pwt_a[] = 3;
var_dump(current($pwt_a), key($pwt_a));
$pwt_a = ['a' => 1, 'b' => 2];
var_dump(prev($pwt_a));
$pwt_a['c'] = 3;
var_dump(current($pwt_a));
$pwt_a = [1, 2, 3];
end($pwt_a);
unset($pwt_a[2]);
var_dump(current($pwt_a));
$pwt_a[] = 4;
var_dump(current($pwt_a), key($pwt_a));
$pwt_a = [1, 2];
end($pwt_a);
next($pwt_a);
array_pop($pwt_a);
$pwt_a[] = 'x';
var_dump(current($pwt_a));
$pwt_a = [1];
next($pwt_a);
$pwt_b = $pwt_a;
$pwt_b[] = 'copy';
var_dump(current($pwt_a), current($pwt_b));
$pwt_a = [1, 2];
foreach ($pwt_a as $pwt_v) {}
$pwt_a[] = 3;
var_dump(current($pwt_a));
--EXPECT--
bool(false)
int(3)
int(2)
bool(false)
int(3)
bool(false)
int(4)
int(3)
int(1)
bool(false)
int(1)
int(1)
