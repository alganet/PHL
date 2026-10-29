--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `=>` directly in a grouping paren of a control head left open is php's parse error at the `=>`, unless an arrow function owns it
--FILE--
<?php
foreach ([
    'foreach ( $m as [ ( "k" => $v ] ) { }',
    'if ( ( "k" => 1 ) {',
    'while ( ( 1 => 2 ) {',
    'for ( ; ( $a => 1 ; ) { }',
    'if ( ( static fn() => 1 ) {',
    'foreach ( ( fn ( $x ) => $x ) as $v ) { }',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": compiled\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    } catch (Error $e) {
        echo json_encode($src), ": ", get_class($e), "\n";
    }
}
?>
--EXPECT--
"foreach ( $m as [ ( \"k\" => $v ] ) { }": syntax error, unexpected token "=>"
"if ( ( \"k\" => 1 ) {": syntax error, unexpected token "=>"
"while ( ( 1 => 2 ) {": syntax error, unexpected token "=>"
"for ( ; ( $a => 1 ; ) { }": syntax error, unexpected token "=>"
"if ( ( static fn() => 1 ) {": syntax error, unexpected token "{"
"foreach ( ( fn ( $x ) => $x ) as $v ) { }": compiled
