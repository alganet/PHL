--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A binary operator with a colon right after it names the colon
--FILE--
<?php
foreach ([
    '(1 ? 2 + : 3);',
    'echo $a ? $b * : $c;',
    'echo $a ? 1 . : 2;',
    'f(a: 1 + : 2);',
    'switch (1) { case 1 + : }',
    '$a = 1; echo $a ? 1 + 2 : 3, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"(1 ? 2 + : 3);": syntax error, unexpected token ":" @1
"echo $a ? $b * : $c;": syntax error, unexpected token ":" @1
"echo $a ? 1 . : 2;": syntax error, unexpected token ":" @1
"f(a: 1 + : 2);": syntax error, unexpected token ":" @1
"switch (1) { case 1 + : }": syntax error, unexpected token ":" @1
3
