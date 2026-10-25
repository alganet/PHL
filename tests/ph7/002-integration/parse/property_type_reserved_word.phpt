--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property type php refuses is its syntax error at the word, not a sentence of PHL's
--FILE--
<?php
foreach ([
    'class C { public finally $p; }',
    'class C { var fn $p; }',
    'class C { public static list $p; }',
    'class C { public readonly echo $p; }',
    'class C { public A|finally $p; }',
    'class C { public ?fn $p; }',
    'class C { public (A&list)|B $p; }',
    'class C { public A B $p; }',
    'class C { public int; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class C { public finally $p; }": syntax error, unexpected token "finally", expecting variable @1
"class C { var fn $p; }": syntax error, unexpected token "fn", expecting variable @1
"class C { public static list $p; }": syntax error, unexpected token "list", expecting variable @1
"class C { public readonly echo $p; }": syntax error, unexpected token "echo", expecting variable @1
"class C { public A|finally $p; }": syntax error, unexpected token "finally" @1
"class C { public ?fn $p; }": syntax error, unexpected token "fn" @1
"class C { public (A&list)|B $p; }": syntax error, unexpected token "list" @1
"class C { public A B $p; }": syntax error, unexpected identifier "B", expecting variable @1
"class C { public int; }": syntax error, unexpected token ";", expecting variable @1
