--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A [...] destructuring assigned by reference is refused at the &, as list() is
--FILE--
<?php
foreach ([
    '[ , , $c ] = & $arr ;',
    '[ $c ] =& $arr ;',
    'echo [ $c ] = & $arr ;',
    'list ( $c ) =& $arr ;',
    '([ $c ]) =& $arr ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$v = 5;
[ $c ] = [ & $v ];
$c = 6;
echo $v, "\n";
--EXPECT--
"[ , , $c ] = & $arr ;": syntax error, unexpected token "&" @1
"[ $c ] =& $arr ;": syntax error, unexpected token "&" @1
"echo [ $c ] = & $arr ;": syntax error, unexpected token "&" @1
"list ( $c ) =& $arr ;": syntax error, unexpected token "&" @1
"([ $c ]) =& $arr ;": syntax error, unexpected token "=" @1
5
