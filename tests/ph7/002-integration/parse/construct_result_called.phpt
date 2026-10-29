--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A call or subscript on isset(), empty() or eval() is named before what it holds
--FILE--
<?php
foreach ([
    'isset ( $a ) ( unset ;',
    'isset ( $a ) [ unset ;',
    'f( isset($a)(1) );',
    'eval("")(1);',
    '[ isset($a)(1) ];',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"isset ( $a ) ( unset ;": syntax error, unexpected token "(" @1
"isset ( $a ) [ unset ;": syntax error, unexpected token "[" @1
"f( isset($a)(1) );": syntax error, unexpected token "(", expecting ")" @1
"eval(\"\")(1);": syntax error, unexpected token "(" @1
"[ isset($a)(1) ];": syntax error, unexpected token "(", expecting "]" @1
