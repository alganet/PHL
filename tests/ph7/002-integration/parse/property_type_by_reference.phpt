--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property type followed by a by-reference & is refused at the &
--FILE--
<?php
foreach ([
    'class P1 { public int & $x; }',
    'class P2 { public ?int &$x = 1; }',
    'class P3 { public int|A & $x; }',
    'class P4 { public (A&B)&$x; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
class Q { public function __construct(public int &$x) {} }
$v = 1;
$q = new Q($v);
echo $q->x, "\n";
--EXPECT--
"class P1 { public int & $x; }": syntax error, unexpected token "&", expecting variable @1
"class P2 { public ?int &$x = 1; }": syntax error, unexpected token "&", expecting variable @1
"class P3 { public int|A & $x; }": syntax error, unexpected token "&", expecting variable @1
"class P4 { public (A&B)&$x; }": syntax error, unexpected token "&", expecting "|" @1
1
