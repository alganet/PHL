--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A named call to a generator or a fiber fills its holes before any check, and its trace lists the frame in parameter order
--INI--
zend.exception_ignore_args=0
--FILE--
<?php
class P { function __construct() { echo "P made\n"; } }
class Q { function __construct() { echo "Q made\n"; } }
function show(Throwable $e) {
    $name = fn($s) => preg_replace('/\{closure:.*\}/', '{closure}', $s);
    echo get_class($e), ': ', $name(preg_replace('/, called in.*/', '', $e->getMessage())), "\n  ";
    $out = [];
    foreach ($e->getTrace()[0]['args'] ?? [] as $k => $a) {
        $out[] = (is_string($k) ? "$k: " : '') . (is_object($a) ? get_class($a) : var_export($a, true));
    }
    echo $name($e->getTrace()[0]['function']), '(', implode(', ', $out), ")\n";
}
function holes($a = new P, int $b = 0, $c = new Q, $d = 0) { yield; }
function reorder(int $a, $b = 7, int $c = 0) { yield; }
function extras(int $a, string ...$r) { yield; }
$cases = [
    fn() => holes(b: "x", d: 1),
    fn() => reorder(c: "x", a: "4"),
    fn() => extras(a: 1, b: []),
    fn() => (new Fiber(function (int $a, $b = 2, int $c = 0) {}))->start(c: "x", a: 1),
];
foreach ($cases as $c) {
    try { $c(); } catch (Throwable $e) { show($e); }
}
--EXPECT--
P made
Q made
TypeError: holes(): Argument #2 ($b) must be of type int, string given
  holes(P, 'x', Q, 1)
TypeError: reorder(): Argument #3 ($c) must be of type int, string given
  reorder(4, 7, 'x')
TypeError: extras(): Argument #2 must be of type string, array given
  extras(1, b: array (
))
TypeError: {closure}(): Argument #3 ($c) must be of type int, string given
  {closure}(1, 2, 'x')
