--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A name after a closure's word, in a literal left open, is named wanting the parameters
--FILE--
<?php
foreach ([
    '[ function f ( ) { } }',
    '$x = [ function g ( ) : iterable { } ;',
    '[ fn f => 1 ;',
    'f( 1, function g () {} ;',
    '[ function & f () {} ;',
    '[ function #[A] () {}, 1 ;',
    '[ function & #[A] () {}, 1 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"[ function f ( ) { } }": syntax error, unexpected identifier "f", expecting "(" @1
"$x = [ function g ( ) : iterable { } ;": syntax error, unexpected identifier "g", expecting "(" @1
"[ fn f => 1 ;": syntax error, unexpected identifier "f", expecting "(" @1
"f( 1, function g () {} ;": syntax error, unexpected identifier "g", expecting "(" @1
"[ function & f () {} ;": syntax error, unexpected identifier "f", expecting "(" @1
"[ function #[A] () {}, 1 ;": syntax error, unexpected token "#[", expecting "(" @1
"[ function & #[A] () {}, 1 ;": syntax error, unexpected token "#[", expecting "(" @1
