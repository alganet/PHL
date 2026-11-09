--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group with no closing bracket ends where php's grammar for it stops, not at the end of the file
--FILE--
<?php
$cases = [
    "#[A\nfunction f() {} echo 'x';",
    "#[A(1)\nclass C {}",
    "#[A, B\n\$x = 1;",
    "#[",
    "#[A",
    "#[A(1)\n",
    "#[A,",
    "#[A\\B",
    "class C { #[A\n public \$x; }",
    "\$f = #[A fn() => 1;",
    "#[A]\n#[B\nfunction f() {}",
    "#[A function f() {}",
    "#[A /* c */ function f() {}",
    "#[A\n// c\nfunction f() {}",
    "#[1\nfunction f() {}",
    "#[A, 1\nfunction f() {}",
    "#[A\\\nfunction f() {}",
    "#[A) function f() {}",
    "function g() { #[A\n}",
    "#[A\n\$x = [1];",
    "#[A(1,,2)\nfunction f() {}",
    "#[A(<<<EOT\n[\nEOT)]\nfunction f() {} echo 'ok';",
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
0: line 2: syntax error, unexpected token "function", expecting "]"
1: line 2: syntax error, unexpected token "class", expecting "]"
2: line 2: syntax error, unexpected variable "$x", expecting "]"
3: line 1: Unclosed '['
4: line 1: Unclosed '['
5: line 2: Unclosed '[' on line 1
6: line 1: Unclosed '['
7: line 1: Unclosed '['
8: line 2: syntax error, unexpected token "public", expecting "]"
9: line 1: syntax error, unexpected token "fn", expecting "]"
10: line 3: syntax error, unexpected token "function", expecting "]"
11: line 1: syntax error, unexpected token "function", expecting "]"
12: line 1: syntax error, unexpected token "function", expecting "]"
13: line 3: syntax error, unexpected token "function", expecting "]"
14: line 1: syntax error, unexpected integer "1"
15: line 1: syntax error, unexpected integer "1", expecting "]"
16: line 1: syntax error, unexpected token "\", expecting "]"
17: line 1: Unclosed '[' does not match ')'
18: line 2: Unclosed '[' on line 1 does not match '}'
19: line 2: syntax error, unexpected variable "$x", expecting "]"
20: line 1: syntax error, unexpected token ",", expecting ")"
ok21: no error
