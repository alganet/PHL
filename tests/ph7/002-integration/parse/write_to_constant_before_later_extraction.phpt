--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An assignment to a constant is refused before a construct after it is read
--FILE--
<?php
foreach ([
    'P = new class ( 1 ) extends $o { } ;',
    'FOO = fn( => 1;',
    'A::K = function ( ; ) {} ;',
    'list ( $a ) = new class extends $o {} ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"P = new class ( 1 ) extends $o { } ;": syntax error, unexpected token "=" @1
"FOO = fn( => 1;": syntax error, unexpected token "=" @1
"A::K = function ( ; ) {} ;": syntax error, unexpected token "=" @1
"list ( $a ) = new class extends $o {} ;": syntax error, unexpected variable "$o" @1
