--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A failing assert() writes a named argument's colon against its name
--INI--
zend.assertions=1
--FILE--
<?php
$cases = [
    fn() => assert(false && f(a: 1, b: [2])),
    fn() => assert(false && new C(array: 1, list: $x ? y : z)),
    fn() => assert(false && $o->m(x: 1) && C::s(y: f(z: 2))),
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
assert(false && f(a: 1, b: [2]))
assert(false && new C(array: 1, list: $x ? y : z))
assert(false && $o->m(x: 1) && C::s(y: f(z: 2)))
