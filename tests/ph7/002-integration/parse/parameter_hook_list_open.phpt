--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parameter's hook list is read hook by hook even when nothing closes it, before the promotion is judged
--FILE--
<?php
foreach ([
    'function f1 ( int $a { , string $b ) {}',
    'function f2 ( $x { return $x ; } }',
    'function f3 ( int $a { = 1 ) {}',
    'fn ( $a { , $b ) => 1;',
    'function f4 ( int $a { get , string $b ) {}',
    'function f5 ( int $a { & , string $b ) {}',
    'class C1 { function __construct(public $a { 1 }) {} }',
    'class C2 { function __construct(public $a { get , $b) {} }',
    'class C3 { function __construct(public $a { get',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    } catch (Error $e) {
        echo json_encode($src), ": ", get_class($e), ": ", $e->getMessage(), "\n";
    }
}
class P { public function __construct(public int $v { get => $this->v * 2; }) {} }
echo (new P(21))->v, "\n";
--EXPECT--
"function f1 ( int $a { , string $b ) {}": syntax error, unexpected token ",", expecting identifier @1
"function f2 ( $x { return $x ; } }": syntax error, unexpected token "return", expecting identifier @1
"function f3 ( int $a { = 1 ) {}": syntax error, unexpected token "=", expecting identifier @1
"fn ( $a { , $b ) => 1;": syntax error, unexpected token ",", expecting identifier @1
"function f4 ( int $a { get , string $b ) {}": syntax error, unexpected token ",", expecting "=>" or ";" or "{" @1
"function f5 ( int $a { & , string $b ) {}": syntax error, unexpected token ",", expecting identifier @1
"class C1 { function __construct(public $a { 1 }) {} }": syntax error, unexpected integer "1", expecting identifier @1
"class C2 { function __construct(public $a { get , $b) {} }": syntax error, unexpected token ",", expecting "=>" or ";" or "{" @1
"class C3 { function __construct(public $a { get": Unclosed '{' @1
42
