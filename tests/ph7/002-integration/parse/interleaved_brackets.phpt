--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Brackets of two kinds closed across each other are refused at the closer, whatever the counts say
--FILE--
<?php
foreach ([
    'unset($b[(]));',
    'unset($a, $b[(]));',
    '$x = $b[(]);',
    'f($b[(]));',
    'echo ([)];',
    'echo $o->{(})};',
    '$b = [[5]]; echo (1 + [2][0]) * $b[(0)][0], "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"unset($b[(]));": Unclosed '(' does not match ']' @1
"unset($a, $b[(]));": Unclosed '(' does not match ']' @1
"$x = $b[(]);": Unclosed '(' does not match ']' @1
"f($b[(]));": Unclosed '(' does not match ']' @1
"echo ([)];": Unclosed '[' does not match ')' @1
"echo $o->{(})};": Unclosed '(' does not match '}' @1
15
