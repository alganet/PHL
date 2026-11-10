--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute whose argument list the input ends inside is read as a call's arguments: the first token they cannot take, or the innermost bracket left open
--FILE--
<?php
$cases = [
    "#[A(1, 2\nfunction f() {}\necho 'x';",
    "#[A(",
    "#[A(1,\nclass C {}",
    "#[A(fn() => [1, 2",
    "#[A('s',\n\$y = 3;",
    "#[A(fn() => 1, function () { return 2; }",
    "#[A, B(1, [2, 3]",
    "#[A(\")\", ']'",
    "#[A(name: 1, other:",
    "#[A(new class { public \$x = 1; }",
    "#[A(1 + \n",
    "#[A(match(1) { 1 => 2 }",
    "#[A(\$x",
    "#[A(\n\n\nfoo()",
    "#[A([1, 2\n}",
    "#[A(1 ?",
    "#[A(a: 1, 2",
    "class C { #[A(1\n public \$x; }",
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
0: line 2: syntax error, unexpected token "function", expecting ")"
1: line 1: Unclosed '('
2: line 2: syntax error, unexpected identifier "C", expecting ":"
3: line 1: Unclosed '['
4: line 2: syntax error, unexpected token ";", expecting ")"
5: line 1: Unclosed '('
6: line 1: Unclosed '('
7: line 1: Unclosed '('
8: line 1: Unclosed '('
9: line 1: Unclosed '('
10: line 2: Unclosed '(' on line 1
11: line 1: Unclosed '('
12: line 1: Unclosed '('
13: line 4: Unclosed '(' on line 1
14: line 2: Unclosed '[' on line 1 does not match '}'
15: line 1: Unclosed '('
16: line 1: Unclosed '('
17: line 2: syntax error, unexpected token "public", expecting ")"
