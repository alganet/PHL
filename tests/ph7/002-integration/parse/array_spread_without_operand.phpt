--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A spread with nothing after it in an array literal names the token in its operand's place
--FILE--
<?php
foreach ([
    '$a = [...];',
    '$a = array(...);',
    '$a = [1, ... ];',
    'f(...[...]);',
    '$a = [... , 1];',
    '$b = [1]; $a = [...$b, 2]; echo count($a), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$a = [...];": syntax error, unexpected token "]" @1
"$a = array(...);": syntax error, unexpected token ")" @1
"$a = [1, ... ];": syntax error, unexpected token "]" @1
"f(...[...]);": syntax error, unexpected token "]" @1
"$a = [... , 1];": syntax error, unexpected token "," @1
2
