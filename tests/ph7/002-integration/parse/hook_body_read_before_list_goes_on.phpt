--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property hook's body is read before the hook list goes on
--FILE--
<?php
foreach ([
    'class H { public string $p { set ( string $v ) { $this -> p = $v } ; get { return 1 ; } } }',
    'class H { public string $p { set { $x 1 ; } new } }',
    'class H { public string $p { set ( string $v ) { $this -> p = strtoupper strtoupper ( $v ) ; } = get { return 1 ; } } }',
    'class H { public int $p = 0 { set { $this->p = $value * 2; } get { return $this->p; } } } $h = new H; $h->p = 3; echo $h->p, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class H { public string $p { set ( string $v ) { $this -> p = $v } ; get { return 1 ; } } }": syntax error, unexpected token "}" @1
"class H { public string $p { set { $x 1 ; } new } }": syntax error, unexpected integer "1" @1
"class H { public string $p { set ( string $v ) { $this -> p = strtoupper strtoupper ( $v ) ; } = get { return 1 ; } } }": syntax error, unexpected identifier "strtoupper" @1
6
