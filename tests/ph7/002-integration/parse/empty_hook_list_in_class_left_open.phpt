--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty hook list in a class the input leaves open lets the members after it be read
--FILE--
<?php
foreach ([
    'class H { public string $p { } ( string $v ) ',
    'class H { public string $p { } ( string $v ) { $this -> { p = 1 ; } get { return $this -> p ; } set }',
    'class H { public string $p { } ',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class H { public string $p { } ( string $v ) ": syntax error, unexpected token "(", expecting "function" @1
"class H { public string $p { } ( string $v ) { $this -> { p = 1 ; } get { return $this -> p ; } set }": syntax error, unexpected token "(", expecting "function" @1
"class H { public string $p { } ": Unclosed '{' @1
