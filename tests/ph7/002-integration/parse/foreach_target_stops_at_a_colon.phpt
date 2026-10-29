--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `:` after a foreach target, its `)` missing, is php's parse error at the `:`
--FILE--
<?php
foreach ([
    'foreach ( $a as $b : endforeach ;',
    'foreach ( $a as $k => [ $b , $c ] : endforeach ;',
    'foreach ( $a as $k => list($b) : endforeach ;',
    'foreach ( $a as : endforeach ;',
    'foreach ( $a as A::$b : endforeach ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"foreach ( $a as $b : endforeach ;": syntax error, unexpected token ":", expecting "->" or "?->" or "[" @1
"foreach ( $a as $k => [ $b , $c ] : endforeach ;": syntax error, unexpected token ":", expecting "->" or "?->" or "[" @1
"foreach ( $a as $k => list($b) : endforeach ;": syntax error, unexpected token ":", expecting ")" @1
"foreach ( $a as : endforeach ;": syntax error, unexpected token ":" @1
"foreach ( $a as A::$b : endforeach ;": syntax error, unexpected token ":", expecting "->" or "?->" or "[" @1
