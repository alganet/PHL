--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Two operands side by side before a refused instanceof operand are named first
--FILE--
<?php
foreach ([
    '$o Bar Foo && ! $p instanceof instanceof;',
    '$o Bar instanceof instanceof;',
    'echo $o Bar instanceof instanceof;',
    '$o instanceof instanceof;',
    '$x = $a ? $b $c instanceof 1 : 2;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$o Bar Foo && ! $p instanceof instanceof;": syntax error, unexpected identifier "Bar" @1
"$o Bar instanceof instanceof;": syntax error, unexpected identifier "Bar" @1
"echo $o Bar instanceof instanceof;": syntax error, unexpected identifier "Bar", expecting "," or ";" @1
"$o instanceof instanceof;": syntax error, unexpected token "instanceof" @1
"$x = $a ? $b $c instanceof 1 : 2;": syntax error, unexpected variable "$c" @1
