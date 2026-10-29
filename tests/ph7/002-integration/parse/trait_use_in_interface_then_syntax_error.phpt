--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait use in an interface loses to a syntax error after it
--FILE--
<?php
foreach ([
    'interface I { use T ; public function f ( ; }',
    'interface I { use T { f as g; } public function f ( ; }',
    'interface I { use T, U ; const C = 1 2; }',
    'interface I { use T ; } $x = ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"interface I { use T ; public function f ( ; }": syntax error, unexpected token ";", expecting variable @1
"interface I { use T { f as g; } public function f ( ; }": syntax error, unexpected token ";", expecting variable @1
"interface I { use T, U ; const C = 1 2; }": syntax error, unexpected integer "2", expecting "," or ";" @1
"interface I { use T ; } $x = ;": syntax error, unexpected token ";" @1
