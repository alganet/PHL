--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An operator after an unclosed {$chain in a string the input ran out in is named
--FILE--
<?php
foreach ([
    'echo "{$b + 1";',
    'echo "{$b === 1";',
    'echo "{$b->c . 1";',
    'echo "{$b ?? 1";',
    'echo "{$b[1] * 2";',
    'echo "{$b ; 1";',
    'echo "{$b , 1";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"echo \"{$b + 1\";": syntax error, unexpected token "+", expecting "->" or "?->" or "[" @1
"echo \"{$b === 1\";": syntax error, unexpected token "===", expecting "->" or "?->" or "[" @1
"echo \"{$b->c . 1\";": syntax error, unexpected token ".", expecting "->" or "?->" or "[" @1
"echo \"{$b ?? 1\";": syntax error, unexpected token "??", expecting "->" or "?->" or "[" @1
"echo \"{$b[1] * 2\";": syntax error, unexpected token "*", expecting "->" or "?->" or "[" @1
"echo \"{$b ; 1\";": syntax error, unexpected token ";", expecting "->" or "?->" or "[" @1
"echo \"{$b , 1\";": syntax error, unexpected token ",", expecting "->" or "?->" or "[" @1
