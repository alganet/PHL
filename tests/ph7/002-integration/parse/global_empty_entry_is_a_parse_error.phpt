--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty entry in a global list is php's parse error where the variable should be
--FILE--
<?php
foreach ([
    'global $g, , $h;',
    'function glf1() { global $g,, $h; }',
    'global $g,;',
    'global $g ,
;',
    'global ,$g;',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
function glf2() { global $gla, $glb; $gla = 1; $glb = 2; }
glf2(); echo $gla + $glb, "\n";
?>
--EXPECT--
"global $g, , $h;": syntax error, unexpected token ",", expecting variable or "$" @1
"function glf1() { global $g,, $h; }": syntax error, unexpected token ",", expecting variable or "$" @1
"global $g,;": syntax error, unexpected token ";", expecting variable or "$" @1
"global $g ,\n;": syntax error, unexpected token ";", expecting variable or "$" @2
"global ,$g;": syntax error, unexpected token ",", expecting variable or "$" @1
3
