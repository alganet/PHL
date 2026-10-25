--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An `&` before an argument is php's parse error, call-time pass-by-reference having left its grammar
--FILE--
<?php
foreach ([
    'f(&$a);',
    '$o->m(&$a);',
    'A::m(&$a);',
    'new A(&$a);',
    'f(1, &$a);',
    'f(a: &$b);',
    'f(&g());',
    'function r(&$x) { $x = 5; } r($v); echo $v, 3 & 1, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"f(&$a);": syntax error, unexpected token "&" @1
"$o->m(&$a);": syntax error, unexpected token "&" @1
"A::m(&$a);": syntax error, unexpected token "&" @1
"new A(&$a);": syntax error, unexpected token "&" @1
"f(1, &$a);": syntax error, unexpected token "&", expecting ")" @1
"f(a: &$b);": syntax error, unexpected token "&" @1
"f(&g());": syntax error, unexpected token "&" @1
51
