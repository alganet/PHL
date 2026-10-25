--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word at the head of a trait adaptation is a method's name, which wants its `as`
--FILE--
<?php
foreach ([
    'trait T1 { use U { as protected n ; } }',
    'trait T2 { use U { insteadof x; } }',
    'trait T3 { use U { list x; } }',
    'trait T4 { use U { new x; } }',
    'trait T5 { use U { and x; } }',
    'trait T6 { use U { m protected n; } }',
    'trait T7 { use U { U::m insteadof new; } }',
    'trait U8 { function new() { return 1; } function clone() { return 2; } } class C8 { use U8 { new as protected n; clone as c2; } } echo (new C8)->c2(), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"trait T1 { use U { as protected n ; } }": syntax error, unexpected token "protected", expecting "as" @1
"trait T2 { use U { insteadof x; } }": syntax error, unexpected identifier "x", expecting "as" @1
"trait T3 { use U { list x; } }": syntax error, unexpected identifier "x", expecting "as" @1
"trait T4 { use U { new x; } }": syntax error, unexpected identifier "x", expecting "as" @1
"trait T5 { use U { and x; } }": syntax error, unexpected identifier "x", expecting "as" @1
"trait T6 { use U { m protected n; } }": syntax error, unexpected token "protected", expecting "::" @1
"trait T7 { use U { U::m insteadof new; } }": syntax error, unexpected token "new" @1
2
