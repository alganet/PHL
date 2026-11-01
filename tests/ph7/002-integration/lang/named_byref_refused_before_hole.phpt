--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A value named for a by-reference parameter is refused before a missing argument
--FILE--
<?php
function two($a, &$e) {}
function three($a, $b, &$e) {}
function typed(int $a, &$e) {}
$cases = [
    fn() => two(e: 42),
    fn() => three(e: 4, b: 2),
    fn() => three(b: 2, e: 4),
    fn() => typed(a: 'x', e: 1 + 1),
    fn() => two(1, e: 42),
];
foreach ($cases as $case) {
    try {
        $case();
        echo "called\n";
    } catch (Error $e) {
        echo get_class($e), ": ", $e->getMessage(), "\n";
    }
}
$v = 1;
two(e: $v, a: 0);
echo "a variable binds\n";
--EXPECT--
Error: two(): Argument #2 ($e) could not be passed by reference
Error: three(): Argument #3 ($e) could not be passed by reference
Error: three(): Argument #3 ($e) could not be passed by reference
Error: typed(): Argument #2 ($e) could not be passed by reference
Error: two(): Argument #2 ($e) could not be passed by reference
a variable binds
