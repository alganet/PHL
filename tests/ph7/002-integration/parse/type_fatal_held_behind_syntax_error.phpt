--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A type php refuses while compiling loses to a syntax error after it, in the same declaration or later in the file
--FILE--
<?php
foreach ([
    'class F1 { const int & X = 1 ; }',
    'class F2 { const int & X ; }',
    'function f3(int & A $x) { } $y = ;',
    'function f4(mixed | int $x) { } $y = ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
"class F1 { const int & X = 1 ; }": syntax error, unexpected token "="
"class F2 { const int & X ; }": syntax error, unexpected token ";"
"function f3(int & A $x) { } $y = ;": syntax error, unexpected token ";"
"function f4(mixed | int $x) { } $y = ;": syntax error, unexpected token ";"
