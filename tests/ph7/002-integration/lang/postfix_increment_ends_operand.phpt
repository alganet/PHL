--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A postfix increment ends its operand: an operator word may follow it, a term may not
--FILE--
<?php
$i = 1; $i++ or print "or ran\n"; echo $i, "\n";
$i = 0; $i++ and print "and ran\n"; echo $i, "\n";
$i = 1; $i-- xor print "xor ran\n"; echo $i, "\n";
$o = new stdClass; $o->n = 1; var_dump($o->n++ instanceof stdClass);
foreach ([
    'while ($x -- fn) {}',
    '$i = 1; echo $i++[0];',
    '$i = 1; echo $i++(0);',
    'f($i++[0]);',
    'f($i++ fn);',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
2
1
xor ran
0
bool(false)
"while ($x -- fn) {}": syntax error, unexpected token "fn" @1
"$i = 1; echo $i++[0];": syntax error, unexpected token "[", expecting "," or ";" @1
"$i = 1; echo $i++(0);": syntax error, unexpected token "(", expecting "," or ";" @1
"f($i++[0]);": syntax error, unexpected token "[", expecting ")" @1
"f($i++ fn);": syntax error, unexpected token "fn", expecting ")" @1
