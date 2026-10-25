--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray `=>` is named with what the construct around it wanted
--FILE--
<?php
foreach ([
    'return 1 => 2;',
    'return => 1;',
    'echo 1 => 2;',
    'echo => 1;',
    'for (;=>;) {}',
    '$a[=>];',
    '$a[1 =>];',
    '$a = [1 => 2 => 3];',
    'const X = 1 => 2;',
    'class A { public $x = 1 => ; }',
    'enum E : string { case B = "b" => ; }',
    '$a = => 1;',
    'return f(=>);',
    'f(1 => 2);',
    'foreach ([1 => 2] as $k => $v) echo $k, $v, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"return 1 => 2;": syntax error, unexpected token "=>", expecting ";" @1
"return => 1;": syntax error, unexpected token "=>", expecting ";" @1
"echo 1 => 2;": syntax error, unexpected token "=>", expecting "," or ";" @1
"echo => 1;": syntax error, unexpected token "=>" @1
"for (;=>;) {}": syntax error, unexpected token "=>", expecting ";" @1
"$a[=>];": syntax error, unexpected token "=>", expecting "]" @1
"$a[1 =>];": syntax error, unexpected token "=>", expecting "]" @1
"$a = [1 => 2 => 3];": syntax error, unexpected token "=>", expecting "]" @1
"const X = 1 => 2;": syntax error, unexpected token "=>", expecting "," or ";" @1
"class A { public $x = 1 => ; }": syntax error, unexpected token "=>", expecting "," or ";" @1
"enum E : string { case B = \"b\" => ; }": syntax error, unexpected token "=>", expecting ";" @1
"$a = => 1;": syntax error, unexpected token "=>" @1
"return f(=>);": syntax error, unexpected token "=>" @1
"f(1 => 2);": syntax error, unexpected token "=>", expecting ")" @1
12
