--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class body or parameter list the file ends in reports its own parse error before the unclosed bracket
--DESCRIPTION--
php's parser goes down the members, or the parameters, to the end of the input,
so their own parse error is the answer, and only a body or list that runs clean
to the end meets the scanner's Unclosed bracket -- before anything linking says.
--FILE--
<?php
foreach ([
    'class CrA { public $x = 1 2',
    'class CrB { public $x = 1;',
    'class CrC { public $x = 1',
    'class CrD { function f() { return 1 2',
    'class CrE extends CrMissing { const C = 1 2',
    'class CrF extends CrMissing { const C = 1;',
    '$o = new class { public $x = 1 2',
    '$o = new class(fn() => 1) { public $x = 1 2',
    "class CrG {\n  public \$x = 1;\n  function f() {}\n\n",
    'class CrH { public function g($a $b',
    'class CrI { public function g($a,',
    'function crf1($a $b',
    'function crf2($a = ',
    'function crf3(int $a, ',
    '$f = function ($a $b',
    '$f = function ($a = 1',
    '$f = fn($a $b',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
var_dump(class_exists('CrB', false), class_exists('CrF', false));
?>
--EXPECT--
"class CrA { public $x = 1 2": syntax error, unexpected integer "2", expecting "," or ";" @1
"class CrB { public $x = 1;": Unclosed '{' @1
"class CrC { public $x = 1": Unclosed '{' @1
"class CrD { function f() { return 1 2": syntax error, unexpected integer "2", expecting ";" @1
"class CrE extends CrMissing { const C = 1 2": syntax error, unexpected integer "2", expecting "," or ";" @1
"class CrF extends CrMissing { const C = 1;": Unclosed '{' @1
"$o = new class { public $x = 1 2": syntax error, unexpected integer "2", expecting "," or ";" @1
"$o = new class(fn() => 1) { public $x = 1 2": syntax error, unexpected integer "2", expecting "," or ";" @1
"class CrG {\n  public $x = 1;\n  function f() {}\n\n": Unclosed '{' on line 1 @5
"class CrH { public function g($a $b": syntax error, unexpected variable "$b", expecting ")" @1
"class CrI { public function g($a,": Unclosed '(' @1
"function crf1($a $b": syntax error, unexpected variable "$b", expecting ")" @1
"function crf2($a = ": Unclosed '(' @1
"function crf3(int $a, ": Unclosed '(' @1
"$f = function ($a $b": syntax error, unexpected variable "$b", expecting ")" @1
"$f = function ($a = 1": Unclosed '(' @1
"$f = fn($a $b": syntax error, unexpected variable "$b", expecting ")" @1
bool(false)
bool(false)
