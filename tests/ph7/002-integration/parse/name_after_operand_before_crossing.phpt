--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A name right after an operand inside a list is php's error, ahead of a crossed closer after it
--FILE--
<?php
foreach ([
    '$x = [ 1 b ) ;',
    'f( [ 1 b ) ;',
    'printf ( "%d" , ... [ 1 b ) ;',
    '$x = [ 1 , 2 b ) ;',
    'f( 1 b ;',
    '$x = [ f(1) b ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
"$x = [ 1 b ) ;": syntax error, unexpected identifier "b", expecting "]"
"f( [ 1 b ) ;": syntax error, unexpected identifier "b", expecting "]"
"printf ( \"%d\" , ... [ 1 b ) ;": syntax error, unexpected identifier "b", expecting "]"
"$x = [ 1 , 2 b ) ;": syntax error, unexpected identifier "b", expecting "]"
"f( 1 b ;": syntax error, unexpected identifier "b", expecting ")"
"$x = [ f(1) b ;": syntax error, unexpected identifier "b", expecting "]"
