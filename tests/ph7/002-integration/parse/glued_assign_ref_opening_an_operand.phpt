--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A glued =& opening an argument or an entry is refused at its =
--FILE--
<?php
foreach ([
    'f(=& $a);',
    'f(1, =& $a);',
    '$x = [=& $a];',
    '$x = [1, =& $a];',
    '$x = array(1, =& $a);',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$a = 1;
$x = [&$a];
$y =& $a;
$x[0] = 2;
echo $a, $y, "\n";
--EXPECT--
"f(=& $a);": syntax error, unexpected token "=" @1
"f(1, =& $a);": syntax error, unexpected token "=", expecting ")" @1
"$x = [=& $a];": syntax error, unexpected token "=", expecting "]" @1
"$x = [1, =& $a];": syntax error, unexpected token "=", expecting "]" @1
"$x = array(1, =& $a);": syntax error, unexpected token "=", expecting ")" @1
22
