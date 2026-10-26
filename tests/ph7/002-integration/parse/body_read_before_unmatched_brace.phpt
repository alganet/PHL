--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A body before an unmatched } is read before the brace is named
--FILE--
<?php
foreach ([
    '$o = new class ( 1 ) extends P { public function f() } } ;',
    '$f = function () { 1 1 } } ;',
    '$x = match(1) { 1 1 } };',
    '$o = new class {} } ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$o = new class ( 1 ) extends P { public function f() } } ;": syntax error, unexpected token "}", expecting ";" or "{" @1
"$f = function () { 1 1 } } ;": syntax error, unexpected integer "1" @1
"$x = match(1) { 1 1 } };": syntax error, unexpected integer "1", expecting "=>" @1
"$o = new class {} } ;": Unmatched '}' @1
