--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Two operands side by side are named before a stray colon after them
--FILE--
<?php
foreach ([
    'lbl lbl : echo 1;',
    '$a b : 1;',
    '1 2 : 3;',
    'echo $a b : 1;',
    'f($a) b : 1;',
    '$a : 1;',
    'lbl: echo "l\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"lbl lbl : echo 1;": syntax error, unexpected identifier "lbl" @1
"$a b : 1;": syntax error, unexpected identifier "b" @1
"1 2 : 3;": syntax error, unexpected integer "2" @1
"echo $a b : 1;": syntax error, unexpected identifier "b", expecting "," or ";" @1
"f($a) b : 1;": syntax error, unexpected identifier "b" @1
"$a : 1;": syntax error, unexpected token ":" @1
l
