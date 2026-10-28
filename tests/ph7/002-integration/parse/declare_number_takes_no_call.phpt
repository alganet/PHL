--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A call, subscript or :: after a number in a declare value wants the list's , or )
--FILE--
<?php
foreach ([
    'declare ( strict_types = 1 ( ) ;',
    'declare ( a = 1 ( ) ) ;',
    'declare ( a = 1 [ 0 ] ) ;',
    'declare ( a = 1.5 ( ) ) ;',
    'declare ( a = 0x1 ( ) ) ;',
    'declare ( a = 1 :: b ) ;',
    'declare ( a = 1 \\ B ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"declare ( strict_types = 1 ( ) ;": syntax error, unexpected token "(", expecting "," or ")" @1
"declare ( a = 1 ( ) ) ;": syntax error, unexpected token "(", expecting "," or ")" @1
"declare ( a = 1 [ 0 ] ) ;": syntax error, unexpected token "[", expecting "," or ")" @1
"declare ( a = 1.5 ( ) ) ;": syntax error, unexpected token "(", expecting "," or ")" @1
"declare ( a = 0x1 ( ) ) ;": syntax error, unexpected token "(", expecting "," or ")" @1
"declare ( a = 1 :: b ) ;": syntax error, unexpected token "::", expecting "," or ")" @1
"declare ( a = 1 \\ B ) ;": syntax error, unexpected token "\", expecting "," or ")" @1
