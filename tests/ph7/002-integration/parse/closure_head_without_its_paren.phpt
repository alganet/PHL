--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure after static or a by-reference & is refused at the token where its ( belongs
--FILE--
<?php
foreach ([
    'echo static fn int $n) => 1;',
    'echo static fn int ... $n ) : int => array_sum ( $n ) ;',
    '$f = fn & $x) => 1;',
    '$f = function & $x) {};',
    '$f = fn & ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$f = static fn &(array &$a) => $a;
$g = static function &() { static $v = 1; return $v; };
$arr = [1, 2];
echo count($f($arr)), $g(), "\n";
--EXPECT--
"echo static fn int $n) => 1;": syntax error, unexpected identifier "int", expecting "(" @1
"echo static fn int ... $n ) : int => array_sum ( $n ) ;": syntax error, unexpected identifier "int", expecting "(" @1
"$f = fn & $x) => 1;": syntax error, unexpected variable "$x", expecting "(" @1
"$f = function & $x) {};": syntax error, unexpected variable "$x", expecting "(" @1
"$f = fn & ;": syntax error, unexpected token ";", expecting "(" @1
21
