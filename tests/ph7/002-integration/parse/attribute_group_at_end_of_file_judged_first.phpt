--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group after the last token is read before the end of the file: its grammar's fault is named first, the attribute compiler's refusals are not
--FILE--
<?php
$cases = [
    "#[A(1 + ]",
    "#[A(1 ; 2)]",
    "#[]",
    "#[A(1,,2)]",
    "#[1]",
    "#[A] #[B(1;2)]",
    "#[A(a: 1, a: 2)] #[B(1,,2)]",
    "function f() {}\n#[A(1 + ]",
    "#[A(fn() => [1, 2, ) ]",
    "#[A]",
    "#[A(...\$a)]",
    "#[A(a: 1, 2)]",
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
0: line 1: Unclosed '(' does not match ']'
1: line 1: syntax error, unexpected token ";", expecting ")"
2: line 1: syntax error, unexpected token "]"
3: line 1: syntax error, unexpected token ",", expecting ")"
4: line 1: syntax error, unexpected integer "1"
5: line 1: syntax error, unexpected token ";", expecting ")"
6: line 1: syntax error, unexpected token ",", expecting ")"
7: line 2: Unclosed '(' does not match ']'
8: line 1: Unclosed '[' does not match ')'
9: line 1: syntax error, unexpected end of file
10: line 1: syntax error, unexpected end of file
11: line 1: syntax error, unexpected end of file
