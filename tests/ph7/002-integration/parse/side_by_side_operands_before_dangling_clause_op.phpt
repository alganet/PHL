--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Two operands side by side in a for clause are named before a dangling comma or decrement after them
--FILE--
<?php
foreach ([
    'for (;; $i ++ $j , ) {}',
    'for ( $i = 0 , $j = 1 ; $i < 10 ; $i ++ -- $j , ) {}',
    'for (;; $i ++ $j , --) {}',
    'for (;; $i++, --) {}',
    'for (;; $a or $b ,) {}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"for (;; $i ++ $j , ) {}": syntax error, unexpected variable "$j", expecting ")" @1
"for ( $i = 0 , $j = 1 ; $i < 10 ; $i ++ -- $j , ) {}": syntax error, unexpected token "--", expecting ")" @1
"for (;; $i ++ $j , --) {}": syntax error, unexpected variable "$j", expecting ")" @1
"for (;; $i++, --) {}": syntax error, unexpected token ")" @1
"for (;; $a or $b ,) {}": syntax error, unexpected token ")" @1
