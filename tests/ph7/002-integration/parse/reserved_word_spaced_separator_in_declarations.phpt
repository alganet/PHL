--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word before a spaced separator names no class in a declaration
--FILE--
<?php
foreach ([
    'try { } catch ( public \A\B $e ) { }',
    'class A1 extends public \B {}',
    'class A2 implements public \B {}',
    'class A3 { use public \B; }',
    'declare(ticks = public \B);',
    '#[public \B] function g() {}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
echo list\Item::class, "\n";
--EXPECT--
"try { } catch ( public \\A\\B $e ) { }": syntax error, unexpected token "public" @1
"class A1 extends public \\B {}": syntax error, unexpected token "public" @1
"class A2 implements public \\B {}": syntax error, unexpected token "public" @1
"class A3 { use public \\B; }": syntax error, unexpected token "public" @1
"declare(ticks = public \\B);": syntax error, unexpected token "public" @1
"#[public \\B] function g() {}": syntax error, unexpected token "public" @1
list\Item
