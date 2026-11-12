--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute nested in an argument list the input ends inside is the bracket left open
--DESCRIPTION--
php's scanner keeps one bracket stack and counts an attribute's `#[` as a `[`
on it, so `#[A(1, #[B` at the end of the input is "Unclosed '['" -- the nested
group's -- and only a bracket opened inside that group (`#[B(2`) is named
instead. Here the nested group is re-read as trivia of its own and never
showed among the outer group's tokens, so the outer list's `(` was named.
A `#[` inside a string or a comment opens nothing.
--FILE--
<?php
$cases = [
    "#[A(1, #[B",
    "#[A(1, #[B(2",
    "#[A(\n1,\n#[B",
    "#[A(\n1, #[B(\n2",
    "#[A(1, #[B, C(3",
    "#[A(1, #[B(\"x[\", 2",
    "#[A(\"#[\", 1",
    "#[A(1, /* #[ */ 2",
    "#[A(1, #[B] fn() => [1,",
    "#[A(1, #[B(#[C",
    "#[A([1, #[B",
    "function f(#[A(1, #[B",
    "#[A(1, // #[ x\n2",
];
foreach ($cases as $i => $code) {
    try {
        eval($code);
        echo "$i: no error\n";
    } catch (ParseError $e) {
        echo "$i: line ", $e->getLine(), ": ", $e->getMessage(), "\n";
    }
}
--EXPECT--
0: line 1: Unclosed '['
1: line 1: Unclosed '('
2: line 3: Unclosed '['
3: line 3: Unclosed '(' on line 2
4: line 1: Unclosed '('
5: line 1: Unclosed '('
6: line 1: Unclosed '('
7: line 1: Unclosed '('
8: line 1: Unclosed '['
9: line 1: Unclosed '['
10: line 1: Unclosed '['
11: line 1: Unclosed '['
12: line 2: Unclosed '(' on line 1
