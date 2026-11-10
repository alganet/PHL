--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unclosed attribute group cut at another group's #[ names that #[ where its ] was wanted
--FILE--
<?php
$cases = [
    "#[A(1)\n#[B(2",
    "#[A(1)\n#[B]\nfunction f() {}",
    "#[A\n#[B",
    "#[#[A]",
    "#[A(1) /* c */ #[B(2)]",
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
0: line 2: syntax error, unexpected token "#[", expecting "]"
1: line 2: syntax error, unexpected token "#[", expecting "]"
2: line 2: syntax error, unexpected token "#[", expecting "]"
3: line 1: syntax error, unexpected token "#["
4: line 1: syntax error, unexpected token "#[", expecting "]"
