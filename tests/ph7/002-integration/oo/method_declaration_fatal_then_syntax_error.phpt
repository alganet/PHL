--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A syntax error in a method php refuses to declare is the answer, ahead of the declaration fatal
--FILE--
<?php
foreach ([
    'class A1 { abstract function f(): ; }',
    'interface I1 { private function f(): ; }',
    'enum E1 { abstract function f() : : int; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class A1 { abstract function f(): ; }": syntax error, unexpected token ";" @1
"interface I1 { private function f(): ; }": syntax error, unexpected token ";" @1
"enum E1 { abstract function f() : : int; }": syntax error, unexpected token ":" @1
