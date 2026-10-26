--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An & opening a call's argument is named before anything after it
--FILE--
<?php
foreach ([
    'f ( & a : 1 ) ;',
    'f ( & ... ) ;',
    'f ( 1, & ... ) ;',
    'C :: sm ( & ... ) ;',
    'f ( & $a ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
function g(&$x) { $x++; }
$v = 1;
g($v);
$w = [ & $v ];
$w[0]++;
echo $v, "\n";
--EXPECT--
"f ( & a : 1 ) ;": syntax error, unexpected token "&" @1
"f ( & ... ) ;": syntax error, unexpected token "&" @1
"f ( 1, & ... ) ;": syntax error, unexpected token "&", expecting ")" @1
"C :: sm ( & ... ) ;": syntax error, unexpected token "&" @1
"f ( & $a ) ;": syntax error, unexpected token "&" @1
3
