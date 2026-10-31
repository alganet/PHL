--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A named call fills its holes before it checks any argument, and its trace lists the frame in parameter order
--INI--
zend.exception_ignore_args=0
--FILE--
<?php
class P { function __construct() { echo "P made\n"; } }
class Q { function __construct() { echo "Q made\n"; } }
function show(Throwable $e) {
    echo get_class($e), ': ', $e->getMessage() === '' ? '' : preg_replace('/, called in.*/', '', $e->getMessage()), "\n  ";
    $out = [];
    foreach ($e->getTrace()[0]['args'] ?? [] as $k => $a) {
        $out[] = (is_string($k) ? "$k: " : '') . (is_object($a) ? get_class($a) : var_export($a, true));
    }
    echo $e->getTrace()[0]['function'], '(', implode(', ', $out), ")\n";
}
function holes($a = new P, int $b = 0, $c = new Q, $d = 0) {}
function unpassed(int $a, $b, $c = 0) {}
function reorder(int $a, int $b, $c = 5, $d = 6) {}
function nullable(?int $a = null, int $b = 1) {}
function extras(int $a, int ...$r) {}
$cases = [
    fn() => holes(b: "x", d: 1),
    fn() => unpassed(a: "x", c: 1),
    fn() => reorder(b: 1, a: "x"),
    fn() => reorder(1, d: 9, b: "x"),
    fn() => nullable(b: "B"),
    fn() => extras(1, 2, q: "3", z: []),
];
foreach ($cases as $c) {
    try { $c(); } catch (Throwable $e) { show($e); }
}
--EXPECT--
P made
Q made
TypeError: holes(): Argument #2 ($b) must be of type int, string given
  holes(P, 'x', Q, 1)
ArgumentCountError: unpassed(): Argument #2 ($b) not passed
  unpassed('x', NULL, 1)
TypeError: reorder(): Argument #1 ($a) must be of type int, string given
  reorder('x', 1)
TypeError: reorder(): Argument #2 ($b) must be of type int, string given
  reorder(1, 'x', 5, 9)
TypeError: nullable(): Argument #2 ($b) must be of type int, string given
  nullable(NULL, 'B')
TypeError: extras(): Argument #3 must be of type int, array given
  extras(1, 2, q: 3, z: array (
))
