--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A binary operator with nothing after it inside a group or an argument names the closer
--FILE--
<?php
foreach ([
    'echo (1 * );',
    'echo (1 and );',
    'echo ($a ?? );',
    'echo ($a ??= );',
    'echo ($a = 1 + );',
    'echo (1 ** );',
    'echo (1 |> );',
    'f(1, 2 . );',
    'f(a: 1 + );',
    'echo ((1 +) + 2);',
    'echo [(1 <=> )];',
    '$a = 1 + ;',
    'echo (1 + 2) * 3, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"echo (1 * );": syntax error, unexpected token ")" @1
"echo (1 and );": syntax error, unexpected token ")" @1
"echo ($a ?? );": syntax error, unexpected token ")" @1
"echo ($a ??= );": syntax error, unexpected token ")" @1
"echo ($a = 1 + );": syntax error, unexpected token ")" @1
"echo (1 ** );": syntax error, unexpected token ")" @1
"echo (1 |> );": syntax error, unexpected token ")" @1
"f(1, 2 . );": syntax error, unexpected token ")" @1
"f(a: 1 + );": syntax error, unexpected token ")" @1
"echo ((1 +) + 2);": syntax error, unexpected token ")" @1
"echo [(1 <=> )];": syntax error, unexpected token ")" @1
"$a = 1 + ;": syntax error, unexpected token ";" @1
9
