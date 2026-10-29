--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group alone in a list element or where a value is owed wants a closure after it; in a global list it is the token refused
--FILE--
<?php
foreach ([
    '$a = [ 1 , #[A] , 2 ];',
    '$a = [ 1, #[A] ];',
    '$a = array( #[A] );',
    'echo 1 , #[A] , 2;',
    'global $a , #[A] ;',
    'return #[A] , 1;',
    'throw #[A] , 1;',
    'const A = #[A] , B = 1;',
    'class C1 { const A = #[A] ; }',
    'class C2 { public $a = #[A] ; }',
    'function f1($a = #[A] , $b) { }',
    '$a = [ 1 #[A] ];',
    '$a = [ #[A] fn() => 1 ];',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": compiled\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
"$a = [ 1 , #[A] , 2 ];": syntax error, unexpected token ",", expecting "function" or "fn" or "static" or "#["
"$a = [ 1, #[A] ];": syntax error, unexpected token "]", expecting "function" or "fn" or "static" or "#["
"$a = array( #[A] );": syntax error, unexpected token ")", expecting "function" or "fn" or "static" or "#["
"echo 1 , #[A] , 2;": syntax error, unexpected token ",", expecting "function" or "fn" or "static" or "#["
"global $a , #[A] ;": syntax error, unexpected token "#[", expecting variable or "$"
"return #[A] , 1;": syntax error, unexpected token ",", expecting "function" or "fn" or "static" or "#["
"throw #[A] , 1;": syntax error, unexpected token ",", expecting "function" or "fn" or "static" or "#["
"const A = #[A] , B = 1;": syntax error, unexpected token ",", expecting "function" or "fn" or "static" or "#["
"class C1 { const A = #[A] ; }": syntax error, unexpected token ";", expecting "function" or "fn" or "static" or "#["
"class C2 { public $a = #[A] ; }": syntax error, unexpected token ";", expecting "function" or "fn" or "static" or "#["
"function f1($a = #[A] , $b) { }": syntax error, unexpected token ",", expecting "function" or "fn" or "static" or "#["
"$a = [ 1 #[A] ];": syntax error, unexpected token "#[", expecting "]"
"$a = [ #[A] fn() => 1 ];": compiled
