--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An interface or trait body the file ends in reports its members' parse error before the unclosed brace
--FILE--
<?php
foreach ([
    'interface ItA { const C = 1 2',
    'interface ItB { function f();',
    'interface ItC extends ItMissing { const C = 1 2',
    'interface ItD extends ItMissing { function f();',
    'trait TrA { public $x = 1 2',
    'trait TrB { function f() {}',
    'trait TrC { use TrMissing; public $x = 1 2',
    'trait TrD { function f() { return 1 2',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
var_dump(interface_exists('ItB', false), trait_exists('TrB', false));
?>
--EXPECT--
"interface ItA { const C = 1 2": syntax error, unexpected integer "2", expecting "," or ";" @1
"interface ItB { function f();": Unclosed '{' @1
"interface ItC extends ItMissing { const C = 1 2": syntax error, unexpected integer "2", expecting "," or ";" @1
"interface ItD extends ItMissing { function f();": Unclosed '{' @1
"trait TrA { public $x = 1 2": syntax error, unexpected integer "2", expecting "," or ";" @1
"trait TrB { function f() {}": Unclosed '{' @1
"trait TrC { use TrMissing; public $x = 1 2": syntax error, unexpected integer "2", expecting "," or ";" @1
"trait TrD { function f() { return 1 2": syntax error, unexpected integer "2", expecting ";" @1
bool(false)
bool(false)
