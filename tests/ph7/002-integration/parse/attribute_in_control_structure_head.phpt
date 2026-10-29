--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group in a control structure's head is php's parse error at its `#[`
--FILE--
<?php
foreach ([
    'if #[A] ( 1 ) ;',
    'while #[A] ( 0 ) ;',
    'for #[A] ( ;; ) ;',
    'foreach #[A] ( [] as $v ) ;',
    'declare #[A] ( ticks = 1 ) ;',
    'try #[A] { } finally {}',
    'if (0) {} elseif #[A] (1) {}',
    'switch (1) #[A] { }',
    '$x = match #[A] (1) { 1 => 2 };',
    'do #[A] { } while (0);',
    'if (0) {} else #[A] {}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"if #[A] ( 1 ) ;": syntax error, unexpected token "#[", expecting "(" @1
"while #[A] ( 0 ) ;": syntax error, unexpected token "#[", expecting "(" @1
"for #[A] ( ;; ) ;": syntax error, unexpected token "#[", expecting "(" @1
"foreach #[A] ( [] as $v ) ;": syntax error, unexpected token "#[", expecting "(" @1
"declare #[A] ( ticks = 1 ) ;": syntax error, unexpected token "#[", expecting "(" @1
"try #[A] { } finally {}": syntax error, unexpected token "#[", expecting "{" @1
"if (0) {} elseif #[A] (1) {}": syntax error, unexpected token "#[", expecting "(" @1
"switch (1) #[A] { }": syntax error, unexpected token "#[", expecting ":" or "{" @1
"$x = match #[A] (1) { 1 => 2 };": syntax error, unexpected token "#[", expecting "(" @1
"do #[A] { } while (0);": syntax error, unexpected token "{", expecting "function" or "fn" or "static" or "#[" @1
"if (0) {} else #[A] {}": syntax error, unexpected token "{", expecting "function" or "fn" or "static" or "#[" @1
