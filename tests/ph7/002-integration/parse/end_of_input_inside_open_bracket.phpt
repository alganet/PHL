--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An expression the input ends inside an open bracket names the bracket
--DESCRIPTION--
When the input ends while a `(`, `[` or `{` is still open, php's scanner
answers the end of the file itself, as "Unclosed 'c'" for the innermost one
(with "on line N" when the file ends on a later line) -- whatever statement
was left unfinished inside it. A condition's own tokens are read first, so
one the parser cannot take among them is the answer instead.
--FILE--
<?php
foreach ([
    'if (1) { $x =',
    'if (1) { $x = 1 +',
    "if (1) {\n\t\$x = 1 +\n",
    'if (1) { f(1,',
    "f(1,\n\n",
    'if (1) { static $a,',
    'while (1) { if (',
    'if (1) { $a = [1,',
    'if (1) { echo 2',
    'if (1) { global $a,',
    '$x = (1 +',
    '$x =',
    'echo 1,',
    'if (1) { echo 2,',
    'if (1) { echo 2,3,',
    'if (1) { echo',
    "function f() {\n\techo 1,\n",
    'if (1) { echo 1; } echo 2,',
    'class A1 {',
    "class A2 {\n\tpublic \$x;\n\n",
    'class A3 { public $x =',
    'class A4 { function f() { $x =',
    'class A5 { public function f(',
    'interface I1 { function f();',
    'trait T1 { function f() {}',
    'enum E1 { case A;',
    '$o = new class { public $x =',
    'function f1($a,',
    'function f2(int',
    "function f3(\n\t\$a = ",
    '$f = function ($a,',
    '$f = fn($a,',
    'if (1) { unset($a,',
    'if (1) { unset(',
    '$x = match($a',
    '$x = match($a) { 1 =>',
    'if (1 2',
    'if ($a, $b',
    'while (1 2',
    'switch ($a $b',
    'if (1) {} elseif (1 2',
    'do {} while (1 2',
    'if ($a +',
    'if ($this = 1',
    "if (\$a\n\t&& \$b",
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " (line ", $e->getLine(), ")\n";
    }
}
?>
--EXPECT--
"if (1) { $x =": Unclosed '{' (line 1)
"if (1) { $x = 1 +": Unclosed '{' (line 1)
"if (1) {\n\t$x = 1 +\n": Unclosed '{' on line 1 (line 3)
"if (1) { f(1,": Unclosed '(' (line 1)
"f(1,\n\n": Unclosed '(' on line 1 (line 3)
"if (1) { static $a,": Unclosed '{' (line 1)
"while (1) { if (": Unclosed '(' (line 1)
"if (1) { $a = [1,": Unclosed '[' (line 1)
"if (1) { echo 2": Unclosed '{' (line 1)
"if (1) { global $a,": Unclosed '{' (line 1)
"$x = (1 +": Unclosed '(' (line 1)
"$x =": syntax error, unexpected end of file (line 1)
"echo 1,": syntax error, unexpected end of file (line 1)
"if (1) { echo 2,": Unclosed '{' (line 1)
"if (1) { echo 2,3,": Unclosed '{' (line 1)
"if (1) { echo": Unclosed '{' (line 1)
"function f() {\n\techo 1,\n": Unclosed '{' on line 1 (line 3)
"if (1) { echo 1; } echo 2,": syntax error, unexpected end of file (line 1)
"class A1 {": Unclosed '{' (line 1)
"class A2 {\n\tpublic $x;\n\n": Unclosed '{' on line 1 (line 4)
"class A3 { public $x =": Unclosed '{' (line 1)
"class A4 { function f() { $x =": Unclosed '{' (line 1)
"class A5 { public function f(": Unclosed '(' (line 1)
"interface I1 { function f();": Unclosed '{' (line 1)
"trait T1 { function f() {}": Unclosed '{' (line 1)
"enum E1 { case A;": Unclosed '{' (line 1)
"$o = new class { public $x =": Unclosed '{' (line 1)
"function f1($a,": Unclosed '(' (line 1)
"function f2(int": Unclosed '(' (line 1)
"function f3(\n\t$a = ": Unclosed '(' on line 1 (line 2)
"$f = function ($a,": Unclosed '(' (line 1)
"$f = fn($a,": Unclosed '(' (line 1)
"if (1) { unset($a,": Unclosed '(' (line 1)
"if (1) { unset(": Unclosed '(' (line 1)
"$x = match($a": Unclosed '(' (line 1)
"$x = match($a) { 1 =>": Unclosed '{' (line 1)
"if (1 2": syntax error, unexpected integer "2" (line 1)
"if ($a, $b": syntax error, unexpected token "," (line 1)
"while (1 2": syntax error, unexpected integer "2" (line 1)
"switch ($a $b": syntax error, unexpected variable "$b" (line 1)
"if (1) {} elseif (1 2": syntax error, unexpected integer "2" (line 1)
"do {} while (1 2": syntax error, unexpected integer "2" (line 1)
"if ($a +": Unclosed '(' (line 1)
"if ($this = 1": Unclosed '(' (line 1)
"if ($a\n\t&& $b": Unclosed '(' on line 1 (line 2)
