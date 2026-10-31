--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An argument TypeError in a variadic tail, a generator or a fiber lists every argument in the trace
--INI--
zend.exception_ignore_args=0
--FILE--
<?php
function show(Throwable $e) {
    $f = $e->getTrace()[0];
    echo get_class($e), ': ', (isset($f['class']) ? $f['class'] . $f['type'] : ''),
        str_starts_with($f['function'], '{closure') ? '{closure}' : $f['function'],
        '(', implode(', ', array_map(fn($a) => is_array($a) ? 'Array' : var_export($a, true), $f['args'] ?? [])), ")\n";
}
function tail(int ...$a) {}
function fixedTail($p, int ...$a) {}
function gen(int $a, array $b) { yield; }
function genTail(int ...$a) { yield; }
class C { function m(string $s, int ...$n) {} }
$cases = [
    fn() => tail("5", "x"),
    fn() => fixedTail([1], 2, "x", 4),
    fn() => tail(...[1, "x"]),
    fn() => (new C)->m("a", 1, [], 3),
    fn() => array_map(function (int ...$a) {}, ["x"]),
    fn() => gen("3", 42),
    fn() => genTail("3", "x"),
    fn() => (new Fiber(function (int $a) {}))->start("x"),
];
foreach ($cases as $c) {
    try { $c(); } catch (Throwable $e) { show($e); }
}
--EXPECT--
TypeError: tail(5, 'x')
TypeError: fixedTail(Array, 2, 'x', 4)
TypeError: tail(1, 'x')
TypeError: C->m('a', 1, Array, 3)
TypeError: {closure}('x')
TypeError: gen(3, 42)
TypeError: genTail(3, 'x')
TypeError: {closure}('x')
