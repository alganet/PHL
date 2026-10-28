--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An ellipsis that ends an argument after other tokens is no first-class callable
--FILE--
<?php
foreach ([
    'f($a = ...);',
    'f(1 + ...);',
    '$o->m(1 + ...);',
    'f(-...);',
    '$g ( $o -> m = ... ) ;',
    'f(1, ...);',
    'f(a: ...);',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
echo strlen(...)("abc"), "\n";
--EXPECT--
"f($a = ...);": syntax error, unexpected token "..." @1
"f(1 + ...);": syntax error, unexpected token "..." @1
"$o->m(1 + ...);": syntax error, unexpected token "..." @1
"f(-...);": syntax error, unexpected token "..." @1
"$g ( $o -> m = ... ) ;": syntax error, unexpected token "..." @1
"f(1, ...);": syntax error, unexpected token ")" @1
"f(a: ...);": syntax error, unexpected token "..." @1
3
