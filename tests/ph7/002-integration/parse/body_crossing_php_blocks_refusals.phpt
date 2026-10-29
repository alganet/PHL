--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A body crossing ?> and <?php is read as one: its errors are php's
--FILE--
<?php
foreach ([
    'class A { function f() { ?>x<?php $x = ; } }',
    'class A { function f() { ?>x<?php } public ?>y<?php function g() {} }',
    'class A { function f() { ?>x',
    '$f = function () { ?>x<?php $y = ; };',
    'class A { function f() { ?>x<?php } ?>',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class A { function f() { ?>x<?php $x = ; } }": syntax error, unexpected token ";" @1
"class A { function f() { ?>x<?php } public ?>y<?php function g() {} }": syntax error, unexpected token ";", expecting variable @1
"class A { function f() { ?>x": Unclosed '{' @1
"$f = function () { ?>x<?php $y = ; };": syntax error, unexpected token ";" @1
"class A { function f() { ?>x<?php } ?>": syntax error, unexpected token ";", expecting "function" @1
