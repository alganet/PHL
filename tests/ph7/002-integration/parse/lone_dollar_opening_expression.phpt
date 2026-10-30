--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A lone `$` that opens an expression names the word after it, wanting a variable; only one right after an operand is refused itself
--FILE--
<?php
foreach ([
    'if ( $a ) { echo 1 ; } $ elseif ( $b ) { }',
    'try { } catch ( E $e ) { } $ finally { }',
    'while ( 1 ) { } $ do { } while ( 0 ) ;',
    'function g() { yield from $ h ( ) ; }',
    '$b $ x ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
"if ( $a ) { echo 1 ; } $ elseif ( $b ) { }": syntax error, unexpected token "elseif", expecting variable or "{" or "$"
"try { } catch ( E $e ) { } $ finally { }": syntax error, unexpected token "finally", expecting variable or "{" or "$"
"while ( 1 ) { } $ do { } while ( 0 ) ;": syntax error, unexpected token "do", expecting variable or "{" or "$"
"function g() { yield from $ h ( ) ; }": syntax error, unexpected identifier "h", expecting variable or "{" or "$"
"$b $ x ;": syntax error, unexpected token "$"
