--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ; inside a parameter's default value is refused there
--FILE--
<?php
foreach ([
    'function f1($a = 1 ; 2) {}',
    'function f2($a = ; 1) {}',
    'class C1 { function m($a = ; 1) {} }',
    'interface I1 { public function f ( int $a = ; 1 ) : static ; }',
    '$f = fn($a = 1 ; 2) => 1;',
    'function f3($a = 1 + ; 2) {}',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
function ok($a = 1, $b = [2, 3]) { return $a + $b[1]; }
echo ok(), "\n";
--EXPECT--
"function f1($a = 1 ; 2) {}": syntax error, unexpected token ";", expecting ")" @1
"function f2($a = ; 1) {}": syntax error, unexpected token ";" @1
"class C1 { function m($a = ; 1) {} }": syntax error, unexpected token ";" @1
"interface I1 { public function f ( int $a = ; 1 ) : static ; }": syntax error, unexpected token ";" @1
"$f = fn($a = 1 ; 2) => 1;": syntax error, unexpected token ";", expecting ")" @1
"function f3($a = 1 + ; 2) {}": syntax error, unexpected token ";" @1
4
