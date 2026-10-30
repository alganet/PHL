--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A recursive count or walk deeper than the native stack is a catchable Error
--INI--
memory_limit=-1
--FILE--
<?php
// A value nested deeper than the native stack: the recursive C walkers answer
// php's catchable stack-size Error instead of running the stack out.
$a = [];
$p = &$a;
for ($i = 0; $i < 200000; $i++) { $p[0] = []; $p = &$p[0]; }
unset($p);
function report(Throwable $e) {
    echo get_class($e), ": ", str_starts_with($e->getMessage(), "Maximum call stack size of ") ? "stack size" : $e->getMessage(), "\n";
}
try { echo count($a, COUNT_RECURSIVE), "\n"; } catch (Error $e) { report($e); }
echo count($a), "\n";
try { array_walk_recursive($a, function () {}); echo "walked\n"; } catch (Error $e) { report($e); }
$shallow = [1, [2, [3]]];
echo count($shallow, COUNT_RECURSIVE), "\n";
array_walk_recursive($shallow, function ($v) { echo $v; });
echo "\n";
--EXPECT--
Error: stack size
1
Error: stack size
5
123
