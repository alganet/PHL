--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
readonly( is a call: a stray token in its arguments wants the list's )
--FILE--
<?php
foreach ([
    'readonly ( RO {',
    'readonly(1 {);',
    'readonly(1, , 2);',
    'readonly(1 2);',
    'readonly class A {} echo "class compiles\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"readonly ( RO {": syntax error, unexpected token "{", expecting ")" @1
"readonly(1 {);": syntax error, unexpected token "{", expecting ")" @1
"readonly(1, , 2);": syntax error, unexpected token ",", expecting ")" @1
"readonly(1 2);": syntax error, unexpected integer "2", expecting ")" @1
class compiles
