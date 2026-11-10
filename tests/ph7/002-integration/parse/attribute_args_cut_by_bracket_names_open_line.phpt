--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute's argument list cut by its group's ] names the line the ( opened on when the ] is on a later one
--FILE--
<?php
$cases = [
    "#[A(1,\n]\nfunction f() {}",
    "#[A(\n1 + 2\n]\nclass C {}",
    "#[A(1, 2]\nfunction f() {}",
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
0: line 2: Unclosed '(' on line 1 does not match ']'
1: line 3: Unclosed '(' on line 1 does not match ']'
2: line 1: Unclosed '(' does not match ']'
