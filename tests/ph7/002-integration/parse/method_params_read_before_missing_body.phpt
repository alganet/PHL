--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A method's parameter list is read before php names a missing body
--FILE--
<?php
foreach ([
    'class R { function f( $b = ) readonly }',
    'class R { function __construct( protected ?string $b = ) readonly }',
    'interface I { function f( $b = ) x }',
    'class R { function f( $b ) readonly }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class R { function f( $b = ) readonly }": syntax error, unexpected token ")" @1
"class R { function __construct( protected ?string $b = ) readonly }": syntax error, unexpected token ")" @1
"interface I { function f( $b = ) x }": syntax error, unexpected token ")" @1
"class R { function f( $b ) readonly }": syntax error, unexpected token "readonly", expecting ";" or "{" @1
