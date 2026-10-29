--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A subscript after new's class name is named before what it holds
--FILE--
<?php
foreach ([
    'new E [ ( ) ;',
    'f( new E [ ( ) );',
    'new N\E [ ( ) ;',
    'new static [ ( ) ;',
    'new $e [ ( ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"new E [ ( ) ;": syntax error, unexpected token "[" @1
"f( new E [ ( ) );": syntax error, unexpected token "[", expecting ")" @1
"new N\\E [ ( ) ;": syntax error, unexpected token "[" @1
"new static [ ( ) ;": syntax error, unexpected token "[" @1
"new $e [ ( ) ;": syntax error, unexpected token ")" @1
