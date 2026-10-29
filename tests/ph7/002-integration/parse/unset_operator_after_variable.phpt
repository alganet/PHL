--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An operator after an unset() variable is php's error at the operator, wanting a dereference, whether or not an operand follows it
--FILE--
<?php
foreach ([
    'unset ( $a & ) ;',
    'unset ( $a -> b & , $c ) ;',
    'unset ( $a + ) ;',
    'unset ( $a = ) ;',
    'unset ( $a , $b [ 0 ] & ) ;',
    'unset ( $c :: $d & ) ;',
    'unset ( $a ++ ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
"unset ( $a & ) ;": syntax error, unexpected token "&", expecting "->" or "?->" or "["
"unset ( $a -> b & , $c ) ;": syntax error, unexpected token "&", expecting "->" or "?->" or "["
"unset ( $a + ) ;": syntax error, unexpected token "+", expecting "->" or "?->" or "["
"unset ( $a = ) ;": syntax error, unexpected token "=", expecting "->" or "?->" or "["
"unset ( $a , $b [ 0 ] & ) ;": syntax error, unexpected token "&", expecting "->" or "?->" or "["
"unset ( $c :: $d & ) ;": syntax error, unexpected token "&", expecting "->" or "?->" or "["
"unset ( $a ++ ) ;": syntax error, unexpected token "++", expecting "->" or "?->" or "["
