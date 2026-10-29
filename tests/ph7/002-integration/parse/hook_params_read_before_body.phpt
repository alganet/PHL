--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property hook's parameter list is read before its body and the rest of the list
--FILE--
<?php
foreach ([
    'class H { public string $p { set ( ( $v ) { $this -> p = strtoupper string $v ) ; } get { return $this -> p ; } } }',
    'class H { public string $p { set ( string $v $this { $this -> p = 1 ; } } get { return ) -> p ; } } }',
    'class H { public string $p { set ( $v = ) { } } }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class H { public string $p { set ( ( $v ) { $this -> p = strtoupper string $v ) ; } get { return $this -> p ; } } }": syntax error, unexpected variable "$v" @1
"class H { public string $p { set ( string $v $this { $this -> p = 1 ; } } get { return ) -> p ; } } }": syntax error, unexpected variable "$this", expecting ")" @1
"class H { public string $p { set ( $v = ) { } } }": syntax error, unexpected token ")" @1
