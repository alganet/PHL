--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A quoted string the input ends inside is named where the parse reaches it
--FILE--
<?php
foreach ([
    'echo 1 "abc',
    '$x = ph"p;',
    "echo 1 'abc",
    'f("abc',
    '$x = [ "a',
    'echo "abc',
    "\$x = 'a",
    'yield 1; $x = "a',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"echo 1 \"abc": syntax error, unexpected double-quote mark, expecting "," or ";" @1
"$x = ph\"p;": syntax error, unexpected double-quote mark @1
"echo 1 'abc": syntax error, unexpected string content "abc", expecting "," or ";" @1
"f(\"abc": Unclosed '(' @1
"$x = [ \"a": Unclosed '[' @1
"echo \"abc": syntax error, unexpected end of file, expecting variable or "${" or "{$" @1
"$x = 'a": syntax error, unexpected string content "a" @1
"yield 1; $x = \"a": syntax error, unexpected end of file, expecting variable or "${" or "{$" @1
