--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parameter's nullable type is no ternary for a stray colon in its default
--FILE--
<?php
foreach ([
    'interface I { public function f ( int $a = 1 , ? string $b = null : static ; }',
    'function f ( ? \A\B $b = null : static ; }',
    '$x = $a ? B : static;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
function g(?string $s = null) { return $s ?? "n"; }
echo g(), "\n";
--EXPECT--
"interface I { public function f ( int $a = 1 , ? string $b = null : static ; }": syntax error, unexpected token ":", expecting ")" @1
"function f ( ? \\A\\B $b = null : static ; }": syntax error, unexpected token ":", expecting ")" @1
"$x = $a ? B : static;": syntax error, unexpected token ";", expecting "::" @1
n
