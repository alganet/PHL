--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A match subject's own syntax error is php's answer ahead of the `{` its arm list wants
--FILE--
<?php
foreach ([
    '$x = match ( float float ) $d;',
    '$x = match ( 1 2 ) $d;',
    'function g1() { match ( yield from h return ) ; }',
    '$x = match ( [ 1 2 ] ) 3;',
    '$x = match ( 1 ) $d;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
"$x = match ( float float ) $d;": syntax error, unexpected identifier "float"
"$x = match ( 1 2 ) $d;": syntax error, unexpected integer "2"
"function g1() { match ( yield from h return ) ; }": syntax error, unexpected token "return"
"$x = match ( [ 1 2 ] ) 3;": syntax error, unexpected integer "2", expecting "]"
"$x = match ( 1 ) $d;": syntax error, unexpected variable "$d", expecting "{"
