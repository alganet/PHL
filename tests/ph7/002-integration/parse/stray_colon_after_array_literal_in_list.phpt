--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray `:` after an array literal element is named with the list's closer, as after any operand
--FILE--
<?php
foreach ([
    'list ( "a" => $x , "b" => [ , $z ] : ) = $arr ;',
    'list ( [ $z ] : ) = $arr ;',
    'echo [1] : 2;',
    '$x = [1] : 2;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"list ( \"a\" => $x , \"b\" => [ , $z ] : ) = $arr ;": syntax error, unexpected token ":", expecting ")" @1
"list ( [ $z ] : ) = $arr ;": syntax error, unexpected token ":", expecting ")" @1
"echo [1] : 2;": syntax error, unexpected token ":", expecting "," or ";" @1
"$x = [1] : 2;": syntax error, unexpected token ":" @1
