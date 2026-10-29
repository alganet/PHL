--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A spread after an empty array element is read, leaving the empty element php's compile fatal
--FILE--
<?php
foreach ([
    '$a = [ 1 , , ... $b ] ; = 1;',
    '$a = [ 1 , , ... ] ;',
    '$a = [ 1 , , ... , 2 ] ;',
    '$a = [ 1 , , ... $b $c ] ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$a = [ 1 , , ... $b ] ; = 1;": syntax error, unexpected token "=", expecting end of file @1
"$a = [ 1 , , ... ] ;": syntax error, unexpected token "]" @1
"$a = [ 1 , , ... , 2 ] ;": syntax error, unexpected token "," @1
"$a = [ 1 , , ... $b $c ] ;": syntax error, unexpected variable "$c", expecting "]" @1
