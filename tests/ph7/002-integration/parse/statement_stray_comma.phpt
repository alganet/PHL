--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A comma at the top level of a statement is the token php names
--DESCRIPTION--
php has no comma operator outside a for() clause, so the first comma at a
statement's top level is its parse error -- also when the input ends right
after it, where there is no expression to build and the end of the file is
not what php reports. A statement whose grammar names its closer (return)
says it wanted that.
--FILE--
<?php
foreach ([
    '$x = 1,',
    '$x = 1, 2,',
    'if (1) { $x = 1,',
    'if (1) { f(),',
    'print 2,',
    'if (1) { print 2,',
    'if (1) { throw $e,',
    'return 1,',
    'if (1) { return 1,',
    'return 1, 2;',
    'function g() { return 1, 2; }',
    'return [1, 2], 3;',
    '$x = 1, 2;',
    '$x = f(1, 2), 3;',
    'for ($i = 0, $j = 1; $i < 2,',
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
"$x = 1,": syntax error, unexpected token "," (line 1)
"$x = 1, 2,": syntax error, unexpected token "," (line 1)
"if (1) { $x = 1,": syntax error, unexpected token "," (line 1)
"if (1) { f(),": syntax error, unexpected token "," (line 1)
"print 2,": syntax error, unexpected token "," (line 1)
"if (1) { print 2,": syntax error, unexpected token "," (line 1)
"if (1) { throw $e,": syntax error, unexpected token "," (line 1)
"return 1,": syntax error, unexpected token ",", expecting ";" (line 1)
"if (1) { return 1,": syntax error, unexpected token ",", expecting ";" (line 1)
"return 1, 2;": syntax error, unexpected token ",", expecting ";" (line 1)
"function g() { return 1, 2; }": syntax error, unexpected token ",", expecting ";" (line 1)
"return [1, 2], 3;": syntax error, unexpected token ",", expecting ";" (line 1)
"$x = 1, 2;": syntax error, unexpected token "," (line 1)
"$x = f(1, 2), 3;": syntax error, unexpected token "," (line 1)
"for ($i = 0, $j = 1; $i < 2,": Unclosed '(' (line 1)
