--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray colon inside a subscript or an array literal wants its ]
--FILE--
<?php
foreach ([
    '$a[:];',
    '$a[f(1) :];',
    '$x = [1 : 2];',
    '$x = [1, :];',
    'echo $a[1 + : 2];',
    '$x = [1 => : 2];',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$a = [1, 2];
echo $a[true ? 1 : 0], "\n";
--EXPECT--
"$a[:];": syntax error, unexpected token ":", expecting "]" @1
"$a[f(1) :];": syntax error, unexpected token ":", expecting "]" @1
"$x = [1 : 2];": syntax error, unexpected token ":", expecting "]" @1
"$x = [1, :];": syntax error, unexpected token ":", expecting "]" @1
"echo $a[1 + : 2];": syntax error, unexpected token ":" @1
"$x = [1 => : 2];": syntax error, unexpected token ":" @1
2
