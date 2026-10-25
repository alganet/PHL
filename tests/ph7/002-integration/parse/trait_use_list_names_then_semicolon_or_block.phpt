--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait use names traits, then takes its `;` or its adaptation block
--FILE--
<?php
foreach ([
    'trait T1 { use U z; }',
    'trait T2 { use use U { } }',
    'class C3 { use U, V W; }',
    'class C4 { use \U\V x; }',
    'class C5 { use U (1); }',
    'class C6 { use U }',
    'class C7 { use function; }',
    'class C8 { use U, function; }',
    'class C9 { use U, }',
    'trait A1 { function a() { return 1; } } trait B1 { function b() { return 2; } } class K1 { use A1, B1; use \A1 { a as aa; } } $c = new K1; echo $c->a(), $c->b(), $c->aa(), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"trait T1 { use U z; }": syntax error, unexpected identifier "z", expecting "," or ";" or "{" @1
"trait T2 { use use U { } }": syntax error, unexpected token "use" @1
"class C3 { use U, V W; }": syntax error, unexpected identifier "W", expecting "," or ";" or "{" @1
"class C4 { use \\U\\V x; }": syntax error, unexpected identifier "x", expecting "," or ";" or "{" @1
"class C5 { use U (1); }": syntax error, unexpected token "(", expecting "," or ";" or "{" @1
"class C6 { use U }": syntax error, unexpected token "}", expecting "," or ";" or "{" @1
"class C7 { use function; }": syntax error, unexpected token "function" @1
"class C8 { use U, function; }": syntax error, unexpected token "function" @1
"class C9 { use U, }": syntax error, unexpected token "}" @1
121
