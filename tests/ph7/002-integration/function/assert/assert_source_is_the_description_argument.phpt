--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
assert() with only its assertion is called with the rendered source as its description
--INI--
zend.assertions=1
zend.exception_ignore_args=0
--FILE--
<?php
function frame(Throwable $e) {
    $top = $e->getTrace()[0];
    if (($top['function'] ?? '') !== 'assert') {
        return '(not an assert frame)';
    }
    return 'assert(' . implode(', ', array_map(fn($a) => var_export($a, true), $top['args'])) . ')';
}
$cases = [
    fn() => assert(0),
    fn() => assert(1 > 2),
    fn() => assert(false, ''),
    fn() => assert(false, null),
    fn() => assert(false, 'given'),
    fn() => assert(false, new RuntimeException('thrown as it is')),
    fn() => assert(assertion: false),
    fn() => assert(description: 'D', assertion: 0),
    fn() => assert(description: 'only'),
    fn() => assert(false, ...[]),
    fn() => call_user_func('assert', false),
];
foreach ($cases as $case) {
    try {
        $case();
    } catch (Throwable $e) {
        echo get_class($e), ': ', var_export($e->getMessage(), true), ' | ', frame($e), "\n";
    }
}
?>
--EXPECT--
AssertionError: 'assert(0)' | assert(0, 'assert(0)')
AssertionError: 'assert(1 > 2)' | assert(false, 'assert(1 > 2)')
AssertionError: '' | assert(false, '')
AssertionError: '' | assert(false, NULL)
AssertionError: 'given' | assert(false, 'given')
RuntimeException: 'thrown as it is' | (not an assert frame)
AssertionError: 'assert(assertion: false)' | assert(false, 'assert(assertion: false)')
AssertionError: 'D' | assert(0, 'D')
Error: 'Named parameter $description overwrites previous argument' | (not an assert frame)
AssertionError: '' | assert(false)
AssertionError: '' | assert(false)
