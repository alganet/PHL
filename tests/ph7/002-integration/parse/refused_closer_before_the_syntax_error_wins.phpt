--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closer php's scanner refuses before the parser's own error is the file's error
--DESCRIPTION--
php's scanner runs one token ahead of its parser and refuses a closer that does
not match the innermost open bracket as it reads it, so a later syntax error
never gets reported.
--FILE--
<?php
foreach ([
    'class UcA { public function m($x)) { return $x; } }',
    'interface UcB { const C = 1; public function f(int $x): void; ) }',
    'unset($a, $b[1); isset($c);',
    'trait UcC { use U { m as protected n ) } abstract public function z(; ; }',
    'switch ($a) { case 1: echo 1; break; default ): echo 2; }',
    'namespace UcN; use A\B as } C;',
    '$v = yield ) $k => $v;',
    ') echo 1;',
    'if ($a) { echo [1, 2); }',
    "if (\$a) {\n  f(1,\n  2];\n}",
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
?>
--EXPECT--
"class UcA { public function m($x)) { return $x; } }": Unclosed '{' does not match ')' @1
"interface UcB { const C = 1; public function f(int $x): void; ) }": Unclosed '{' does not match ')' @1
"unset($a, $b[1); isset($c);": Unclosed '[' does not match ')' @1
"trait UcC { use U { m as protected n ) } abstract public function z(; ; }": Unclosed '{' does not match ')' @1
"switch ($a) { case 1: echo 1; break; default ): echo 2; }": Unclosed '{' does not match ')' @1
"namespace UcN; use A\\B as } C;": Unmatched '}' @1
"$v = yield ) $k => $v;": Unmatched ')' @1
") echo 1;": Unmatched ')' @1
"if ($a) { echo [1, 2); }": Unclosed '[' does not match ')' @1
"if ($a) {\n  f(1,\n  2];\n}": Unclosed '(' on line 2 does not match ']' @3
