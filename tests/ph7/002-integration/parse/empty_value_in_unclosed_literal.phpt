--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An entry's => with no value inside a literal left open is named at the token after it
--FILE--
<?php
foreach ([
    '$a = [1, [2, 3 => ];',
    '$a = [1, [2, 3 => , 4];',
    '$a = [1 => , 2;',
    '$a = array(1, array(2 => ), 3;',
    '$a = [1 => ;',
    '$a = [1, [2, 3 => 4];',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$a = [1, [2, 3 => ];": syntax error, unexpected token "]" @1
"$a = [1, [2, 3 => , 4];": syntax error, unexpected token "," @1
"$a = [1 => , 2;": syntax error, unexpected token "," @1
"$a = array(1, array(2 => ), 3;": syntax error, unexpected token ")" @1
"$a = [1 => ;": syntax error, unexpected token ";" @1
"$a = [1, [2, 3 => 4];": syntax error, unexpected token ";", expecting "]" @1
