--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
next(), prev(), end() and reset() on a copy move that copy's pointer only, from where it stood
--FILE--
<?php
$ppt_a = [1, 2, 3];
$ppt_b = $ppt_a;
next($ppt_b);
echo current($ppt_a), current($ppt_b), "\n";
$ppt_a = [1, 2, 3];
next($ppt_a);
$ppt_b = $ppt_a;
echo current($ppt_b);
next($ppt_b);
echo current($ppt_a), current($ppt_b), "\n";
function ppt_f(array $x) { next($x); return current($x); }
$ppt_a = [1, 2, 3];
echo ppt_f($ppt_a), current($ppt_a), "\n";
$ppt_a = [1, 2, 3];
$ppt_c = $ppt_a;
end($ppt_c);
$ppt_c[] = 4;
echo current($ppt_a), current($ppt_c), "\n";
$ppt_a = [1, 2, 3];
$ppt_b = $ppt_a;
reset($ppt_b);
end($ppt_a);
echo current($ppt_a), current($ppt_b), "\n";
$ppt_a = ['p' => 1, 'q' => 2, 'r' => 3];
next($ppt_a);
next($ppt_a);
$ppt_b = $ppt_a;
prev($ppt_b);
echo key($ppt_a), key($ppt_b), "\n";
$ppt_a = [1, 2];
next($ppt_a);
$ppt_b = $ppt_a;
$ppt_b[] = 3;
echo current($ppt_a), current($ppt_b), "\n";
$ppt_a = [1, 2];
end($ppt_a);
next($ppt_a);
$ppt_b = $ppt_a;
var_dump(next($ppt_b), current($ppt_a));
--EXPECT--
12
223
21
13
31
rq
22
int(2)
bool(false)
