--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A [ right after a number literal is named before what the subscript holds
--FILE--
<?php
foreach ([
    'static $s = 1 [ , 2 ];',
    'static $s = 1 [1, 2];',
    '$x = 1.5 [ , 2];',
    'f(1 [ , 2]);',
    '$x = [1 [ , 2]];',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
echo "ab"[0], [7][0], "\n";
--EXPECT--
"static $s = 1 [ , 2 ];": syntax error, unexpected token "[", expecting "," or ";" @1
"static $s = 1 [1, 2];": syntax error, unexpected token "[", expecting "," or ";" @1
"$x = 1.5 [ , 2];": syntax error, unexpected token "[" @1
"f(1 [ , 2]);": syntax error, unexpected token "[", expecting ")" @1
"$x = [1 [ , 2]];": syntax error, unexpected token "[", expecting "]" @1
a7
