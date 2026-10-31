--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An internal call refused by its arity or type screen lists its arguments in the trace
--INI--
zend.exception_ignore_args=0
--FILE--
<?php
function show(Throwable $e) {
    $f = $e->getTrace()[0];
    echo get_class($e), ': ', (isset($f['class']) ? $f['class'] . $f['type'] : ''), $f['function'],
        '(', implode(', ', array_map(fn($a) => is_object($a) ? 'Object(' . get_class($a) . ')' : var_export($a, true), $f['args'] ?? [])), ")\n";
}
function g() { yield; }
$cases = [
    fn() => str_repeat("a", "x"),
    fn() => strlen("a", "b"),
    fn() => str_repeat("a"),
    fn() => str_repeat(times: "x", string: "a"),
    fn() => new Exception(new stdClass),
    fn() => new ArrayObject(1, "x"),
    fn() => g()->throw(new stdClass),
];
foreach ($cases as $c) {
    try { $c(); } catch (Throwable $e) { show($e); }
}
--EXPECT--
TypeError: str_repeat('a', 'x')
ArgumentCountError: strlen('a', 'b')
ArgumentCountError: str_repeat('a')
TypeError: str_repeat('a', 'x')
TypeError: Exception->__construct(Object(stdClass))
TypeError: ArrayObject->__construct(1, 'x')
TypeError: Generator->throw(Object(stdClass))
