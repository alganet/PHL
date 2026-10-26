--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ; inside a method's parameter list is named where the parameters stop
--FILE--
<?php
foreach ([
    'interface I1 { const C = 1 ; public function f ( int ; ) : void $x }',
    'trait T1 { abstract public function z ( ; ) }',
    'interface I2 { public function f ( int $a ; 1 ) : static ; }',
    'class C1 { function m ( $a , ; ) {} }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
abstract class Ok { abstract function f(int $x, $y = [1, 2]); }
echo "ok\n";
--EXPECT--
"interface I1 { const C = 1 ; public function f ( int ; ) : void $x }": syntax error, unexpected token ";", expecting variable @1
"trait T1 { abstract public function z ( ; ) }": syntax error, unexpected token ";", expecting variable @1
"interface I2 { public function f ( int $a ; 1 ) : static ; }": syntax error, unexpected token ";", expecting ")" @1
"class C1 { function m ( $a , ; ) {} }": syntax error, unexpected token ";", expecting variable @1
ok
