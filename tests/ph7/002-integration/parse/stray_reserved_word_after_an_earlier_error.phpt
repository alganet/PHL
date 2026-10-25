--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word that opens no operand is named only once what stands before it has been judged
--FILE--
<?php
foreach ([
    '$z : echo $x;',
    'if (1) $z : echo 1;',
    'while ($x--) $z : echo $x; endwhile;',
    '$a ? $b : echo 1;',
    '$a + echo 1;',
    '$a = [1, echo];',
    'echo 1 + case;',
    'f(1, echo 2);',
    'function h(...$a) { return count($a); } echo h(echo: 1, class: 2, list: 3), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$z : echo $x;": syntax error, unexpected token ":" @1
"if (1) $z : echo 1;": syntax error, unexpected token ":" @1
"while ($x--) $z : echo $x; endwhile;": syntax error, unexpected token ":" @1
"$a ? $b : echo 1;": syntax error, unexpected token "echo" @1
"$a + echo 1;": syntax error, unexpected token "echo" @1
"$a = [1, echo];": syntax error, unexpected token "echo", expecting "]" @1
"echo 1 + case;": syntax error, unexpected token "case" @1
"f(1, echo 2);": syntax error, unexpected integer "2", expecting ":" @1
3
