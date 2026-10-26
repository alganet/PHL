--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A syntax error after a method declared without a body is the answer, ahead of the missing-body fatal
--FILE--
<?php
foreach ([
    'class A { function __construct ( ) ; { } }',
    'enum E : string { case A = "a" ; public function l ( ) ; : string { return 1 ; } }',
    'class B { function f() ; 1 }',
    'class C { function f() ; public $x = 1 2; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class A { function __construct ( ) ; { } }": syntax error, unexpected token "{", expecting "function" @1
"enum E : string { case A = \"a\" ; public function l ( ) ; : string { return 1 ; } }": syntax error, unexpected token ":", expecting "function" @1
"class B { function f() ; 1 }": syntax error, unexpected integer "1", expecting "function" @1
"class C { function f() ; public $x = 1 2; }": syntax error, unexpected integer "2", expecting "," or ";" @1
