--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A throw, print or yield operand is read before an unmatched closer after it
--FILE--
<?php
foreach ([
    '$v = $a ?-> b ( ) ?-> c ?? throw new E "x" ) ;',
    'print $a $b ) ;',
    'yield $k => $a $b ) ;',
    'f(print $a $b ) ) ;',
    'print 1 ) ;',
    'yield $a => ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
function g() { yield 1 => 2; }
foreach (g() as $k => $v) echo $k, $v, "\n";
--EXPECT--
"$v = $a ?-> b ( ) ?-> c ?? throw new E \"x\" ) ;": syntax error, unexpected double-quoted string "x" @1
"print $a $b ) ;": syntax error, unexpected variable "$b" @1
"yield $k => $a $b ) ;": syntax error, unexpected variable "$b" @1
"f(print $a $b ) ) ;": syntax error, unexpected variable "$b", expecting ")" @1
"print 1 ) ;": Unmatched ')' @1
"yield $a => ) ;": Unmatched ')' @1
12
