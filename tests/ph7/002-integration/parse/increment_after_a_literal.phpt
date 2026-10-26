--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An increment right after a literal is named where php's parser stops
--FILE--
<?php
foreach ([
    '$i = 0 -- $j = 1;',
    'for ( $i = 0 -- $j = 1 ; ; ) {}',
    'f( 0 -- $j = 1 );',
    '$a = [ "a" ++ $j = 1 ];',
    "echo 'b' -- \$j = 1;",
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$x = 5;
echo 3 - --$x, " ", 2 + ++$x, "\n";
--EXPECT--
"$i = 0 -- $j = 1;": syntax error, unexpected token "--" @1
"for ( $i = 0 -- $j = 1 ; ; ) {}": syntax error, unexpected token "--", expecting ";" @1
"f( 0 -- $j = 1 );": syntax error, unexpected token "--", expecting ")" @1
"$a = [ \"a\" ++ $j = 1 ];": syntax error, unexpected token "++", expecting "]" @1
"echo 'b' -- $j = 1;": syntax error, unexpected token "--", expecting "," or ";" @1
-1 7
