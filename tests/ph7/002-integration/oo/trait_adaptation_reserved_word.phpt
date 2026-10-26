--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word naming a trait in an adaptation is refused at the word
--FILE--
<?php
foreach ([
    'class R1 { use T1, T2 { T1::f insteadof insteadof T2; } }',
    'class R2 { use T1, T2 { T1::f insteadof fn T2; } }',
    'class R3 { use T1, T2 { T1::f insteadof T2, fn; } }',
    'class R4 { use T1 { fn::f as g; } }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
trait TA { function f() { echo "A"; } }
trait TB { function f() { echo "B"; } }
class R { use TA, TB { TA::f insteadof TB; TB::f as g; } }
$r = new R; $r->f(); $r->g(); echo "\n";
--EXPECT--
"class R1 { use T1, T2 { T1::f insteadof insteadof T2; } }": syntax error, unexpected token "insteadof" @1
"class R2 { use T1, T2 { T1::f insteadof fn T2; } }": syntax error, unexpected token "fn" @1
"class R3 { use T1, T2 { T1::f insteadof T2, fn; } }": syntax error, unexpected token "fn" @1
"class R4 { use T1 { fn::f as g; } }": syntax error, unexpected token "::", expecting "as" @1
AB
