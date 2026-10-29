--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word that opens no operand leaves a yield bare, and php names it where the statement wanted its end
--FILE--
<?php
foreach ([
    'function g1() { return yield use ( ) ; }',
    'function g2() { return yield class 1; }',
    'function g3() { echo yield else; }',
    'function g4() { $x = yield use 1; }',
    'function g5() { return yield or 1; }',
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
"function g1() { return yield use ( ) ; }": syntax error, unexpected token "use", expecting ";"
"function g2() { return yield class 1; }": syntax error, unexpected token "class", expecting ";"
"function g3() { echo yield else; }": syntax error, unexpected token "else", expecting "," or ";"
"function g4() { $x = yield use 1; }": syntax error, unexpected token "use"
"function g5() { return yield or 1; }": compiled
