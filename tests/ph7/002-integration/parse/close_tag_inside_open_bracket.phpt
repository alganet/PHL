--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ?> inside an open ( or [ is php's ; there, named in the bracket's context
--FILE--
<?php
foreach ([
    'for ( $i = 0 ?><?php ; $i < 2 ; $i ++ ) { }',
    'for ( $i ?><?php = 0 ; $i < 2 ; $i ++ ) { }',
    '$x = match ( $a ?><?php ) { 1 => 2 } ;',
    '$g = fn ( $x ?><?php ) => $x ;',
    'declare ( strict_types = 1 ?><?php ) ;',
    '$a = [ 1 , ?><?php 2 ] ;',
    'f( 1 ?>x<?php );',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"for ( $i = 0 ?><?php ; $i < 2 ; $i ++ ) { }": syntax error, unexpected token ";", expecting ")" @1
"for ( $i ?><?php = 0 ; $i < 2 ; $i ++ ) { }": syntax error, unexpected token "=", expecting ";" @1
"$x = match ( $a ?><?php ) { 1 => 2 } ;": syntax error, unexpected token ";" @1
"$g = fn ( $x ?><?php ) => $x ;": syntax error, unexpected token ";", expecting ")" @1
"declare ( strict_types = 1 ?><?php ) ;": syntax error, unexpected token ";", expecting "," or ")" @1
"$a = [ 1 , ?><?php 2 ] ;": syntax error, unexpected token ";", expecting "]" @1
"f( 1 ?>x<?php );": syntax error, unexpected token ";", expecting ")" @1
