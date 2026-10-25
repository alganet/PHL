--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A comma where the statement takes none is named before any error after it, and after any before it
--FILE--
<?php
foreach ([
    'g , ( );',
    '$a , ();',
    '{ g , ( ) ; }',
    '$a = 1 , ( );',
    'return 1, ();',
    'while (1, ()) {}',
    '() , 1;',
    'echo 1 , ( ) ;',
    '$a = , 1;',
    '$x = 1,',
    'for ($i = 0, $j = 1; $i < 1, $j < 2; $i++, $j++) echo "f\n";',
    'echo match(1) { 1, 2 => "m", default => 4 }, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"g , ( );": syntax error, unexpected token "," @1
"$a , ();": syntax error, unexpected token "," @1
"{ g , ( ) ; }": syntax error, unexpected token "," @1
"$a = 1 , ( );": syntax error, unexpected token "," @1
"return 1, ();": syntax error, unexpected token ",", expecting ";" @1
"while (1, ()) {}": syntax error, unexpected token "," @1
"() , 1;": syntax error, unexpected token ")" @1
"echo 1 , ( ) ;": syntax error, unexpected token ")" @1
"$a = , 1;": syntax error, unexpected token "," @1
"$x = 1,": syntax error, unexpected token "," @1
f
m
