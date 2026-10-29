--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
After `new E ::` only a static property's variable continues the class reference, and a missing one is wanted by name
--FILE--
<?php
foreach ([
    '$v = new E :: 1 ;',
    '$v = new E :: ;',
    'f(new E :: );',
    '$v = new $c :: [1];',
    '$v = new E :: $x :: 1;',
    '$v = new $a->b :: ;',
    'f(new (E) :: 1);',
    '$v = new E() :: 1;',
    '$v = (new E) :: ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
class E { public static $c = 'E'; }
$o = new E::$c;
echo get_class($o), "\n";
--EXPECT--
"$v = new E :: 1 ;": syntax error, unexpected integer "1", expecting variable or "$" @1
"$v = new E :: ;": syntax error, unexpected token ";", expecting variable or "$" @1
"f(new E :: );": syntax error, unexpected token ")", expecting variable or "$" @1
"$v = new $c :: [1];": syntax error, unexpected token "[", expecting variable or "$" @1
"$v = new E :: $x :: 1;": syntax error, unexpected integer "1", expecting variable or "$" @1
"$v = new $a->b :: ;": syntax error, unexpected token ";", expecting variable or "$" @1
"f(new (E) :: 1);": syntax error, unexpected token "::", expecting ")" @1
"$v = new E() :: 1;": syntax error, unexpected integer "1" @1
"$v = (new E) :: ;": syntax error, unexpected token ";" @1
E
