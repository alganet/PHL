--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A prefix ++ or -- on a name or literal wants its dereference whatever token follows
--FILE--
<?php
foreach ([
    '--X 1;',
    '++X $a;',
    '--"s" 1;',
    "--'s' X;",
    '--X::Y 1;',
    '--\A\B 1;',
    'f(--X 1);',
    '[--X 1];',
    '$a = --X 1;',
    '--X-- 1;',
    '++X++ $b;',
    '--X;',
    '--$a 1;',
    '--X->y 1;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
--EXPECT--
"--X 1;": syntax error, unexpected integer "1", expecting "->" or "?->" or "["
"++X $a;": syntax error, unexpected variable "$a", expecting "->" or "?->" or "["
"--\"s\" 1;": syntax error, unexpected integer "1", expecting "->" or "?->" or "["
"--'s' X;": syntax error, unexpected identifier "X", expecting "->" or "?->" or "["
"--X::Y 1;": syntax error, unexpected integer "1", expecting "->" or "?->" or "["
"--\\A\\B 1;": syntax error, unexpected integer "1", expecting "->" or "?->" or "["
"f(--X 1);": syntax error, unexpected integer "1", expecting "->" or "?->" or "["
"[--X 1];": syntax error, unexpected integer "1", expecting "->" or "?->" or "["
"$a = --X 1;": syntax error, unexpected integer "1", expecting "->" or "?->" or "["
"--X-- 1;": syntax error, unexpected token "--", expecting "->" or "?->" or "["
"++X++ $b;": syntax error, unexpected token "++", expecting "->" or "?->" or "["
"--X;": syntax error, unexpected token ";", expecting "->" or "?->" or "["
"--$a 1;": syntax error, unexpected integer "1"
"--X->y 1;": syntax error, unexpected integer "1"
