--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A failing assert() keeps every closing parenthesis after a first-class callable
--INI--
zend.assertions=1
--FILE--
<?php
$cases = [
    fn() => assert(false && foo(baz(...))),
    fn() => assert(false && foo(bar(baz(...)))),
    fn() => assert(false && foo() |> (bar() |> baz(...))),
    fn() => assert(false && [A::m(...), $o->m(...)]),
    fn() => assert(strlen(...) === 1),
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
assert(false && foo(baz(...)))
assert(false && foo(bar(baz(...))))
assert(false && foo() |> (bar() |> baz(...)))
assert(false && [A::m(...), $o->m(...)])
assert(strlen(...) === 1)
