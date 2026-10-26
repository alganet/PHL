--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An array literal unset() is given is read before it is refused as no variable
--FILE--
<?php
foreach ([
    'unset ( $a , [ $b 1 ] ) ;',
    'unset ( array( $b 1 ) ) ;',
    'unset ( [ $b ] ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$a = [1, 2];
unset($a[0]);
echo count($a), "\n";
--EXPECT--
"unset ( $a , [ $b 1 ] ) ;": syntax error, unexpected integer "1", expecting "]" @1
"unset ( array( $b 1 ) ) ;": syntax error, unexpected integer "1", expecting ")" @1
"unset ( [ $b ] ) ;": syntax error, unexpected token ")", expecting "->" or "?->" or "[" @1
1
