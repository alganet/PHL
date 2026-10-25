--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A comma right after -> or ?-> in a list is named wanting the member's name
--FILE--
<?php
foreach ([
    'f($c->, d);',
    'isset($c?->, 1);',
    'isset($c -> , d);',
    'for ($c->, 1;;) {}',
    'f($c::, 1);',
    'unset($c->, d);',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"f($c->, d);": syntax error, unexpected token ",", expecting identifier or variable or "{" or "$" @1
"isset($c?->, 1);": syntax error, unexpected token ",", expecting identifier or variable or "{" or "$" @1
"isset($c -> , d);": syntax error, unexpected token ",", expecting identifier or variable or "{" or "$" @1
"for ($c->, 1;;) {}": syntax error, unexpected token ",", expecting identifier or variable or "{" or "$" @1
"f($c::, 1);": syntax error, unexpected token "," @1
"unset($c->, d);": syntax error, unexpected token ",", expecting identifier or variable or "{" or "$" @1
