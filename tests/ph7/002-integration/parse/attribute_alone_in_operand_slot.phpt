--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group alone in a construct's head, a for clause or a list slot wants a closure after it; in a foreach target it is the token refused
--FILE--
<?php
foreach ([
    'if ( #[A] ) { }',
    'if (1) { } elseif ( #[A] ) { }',
    'while ( #[A] ): endwhile;',
    'do { } while ( #[A] );',
    'switch ( #[A] ) { }',
    '$m = match ( #[A] ) { };',
    'foreach ( #[A] as $x ) { }',
    'foreach ( $a as #[A] ) { }',
    'foreach ( $a as $k => & #[A] ) { }',
    'for ( #[A] ; ; ) { }',
    'for ( ; 1, #[A] ; ) { }',
    'for ( ; ; #[A] ) { }',
    'list ( #[A] ) = $a;',
    '[ $a, #[A] ] = $b;',
    '[ $a #[A] ] = $b;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
"if ( #[A] ) { }": syntax error, unexpected token ")", expecting "function" or "fn" or "static" or "#["
"if (1) { } elseif ( #[A] ) { }": syntax error, unexpected token ")", expecting "function" or "fn" or "static" or "#["
"while ( #[A] ): endwhile;": syntax error, unexpected token ")", expecting "function" or "fn" or "static" or "#["
"do { } while ( #[A] );": syntax error, unexpected token ")", expecting "function" or "fn" or "static" or "#["
"switch ( #[A] ) { }": syntax error, unexpected token ")", expecting "function" or "fn" or "static" or "#["
"$m = match ( #[A] ) { };": syntax error, unexpected token ")", expecting "function" or "fn" or "static" or "#["
"foreach ( #[A] as $x ) { }": syntax error, unexpected token "as", expecting "function" or "fn" or "static" or "#["
"foreach ( $a as #[A] ) { }": syntax error, unexpected token "#["
"foreach ( $a as $k => & #[A] ) { }": syntax error, unexpected token "#["
"for ( #[A] ; ; ) { }": syntax error, unexpected token ";", expecting "function" or "fn" or "static" or "#["
"for ( ; 1, #[A] ; ) { }": syntax error, unexpected token ";", expecting "function" or "fn" or "static" or "#["
"for ( ; ; #[A] ) { }": syntax error, unexpected token ")", expecting "function" or "fn" or "static" or "#["
"list ( #[A] ) = $a;": syntax error, unexpected token ")", expecting "function" or "fn" or "static" or "#["
"[ $a, #[A] ] = $b;": syntax error, unexpected token "]", expecting "function" or "fn" or "static" or "#["
"[ $a #[A] ] = $b;": syntax error, unexpected token "#[", expecting "]"
