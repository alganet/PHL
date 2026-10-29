--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A lone `$` right after an operand is the token php refuses, ahead of the name apart from it
--FILE--
<?php
foreach ([
    '$b $ function;',
    '$a = $b $ x;',
    'echo $b $ x;',
    'f($b $ x);',
    '[$b $ x];',
    'return $b $ x;',
    '$i++ $ x;',
    '$ x;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
"$b $ function;": syntax error, unexpected token "$"
"$a = $b $ x;": syntax error, unexpected token "$"
"echo $b $ x;": syntax error, unexpected token "$", expecting "," or ";"
"f($b $ x);": syntax error, unexpected token "$", expecting ")"
"[$b $ x];": syntax error, unexpected token "$", expecting "]"
"return $b $ x;": syntax error, unexpected token "$", expecting ";"
"$i++ $ x;": syntax error, unexpected token "$"
"$ x;": syntax error, unexpected identifier "x", expecting variable or "{" or "$"
