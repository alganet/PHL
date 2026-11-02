--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A failing assert() keeps the closing parenthesis of a call written with a trailing comma
--INI--
zend.assertions=1
--FILE--
<?php
$cases = [
    fn() => assert(false && f(1, )),
    fn() => assert(false && f(g(1, ), )),
    fn() => assert(false && $o->m(x: 1, )->n(2, )),
    fn() => assert(false && C::s(1, ) && new C(1, )),
];
foreach ($cases as $case) {
    try {
        $case();
    } catch (AssertionError $e) {
        echo $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
assert(false && f(1))
assert(false && f(g(1)))
assert(false && $o->m(x: 1)->n(2))
assert(false && C::s(1) && new C(1))
