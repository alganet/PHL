--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property default that runs into the class body's end wants its , or ;
--FILE--
<?php
foreach ([
    'class A1 { var $x = 1 }',
    'class A2 { public int $x = 1 }',
    'class A3 { static $x = [1, 2] }',
    'class A4 { var $x = 1, $y = 2 }',
    'trait T5 { public $x = 1 }',
    'class A6 { public $f = 1 public $g; }',
    'class A7 { public $x = 1; public string $w = "i" { get => $this->w . "!"; } } echo (new A7)->x, (new A7)->w, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class A1 { var $x = 1 }": syntax error, unexpected token "}", expecting "," or ";" @1
"class A2 { public int $x = 1 }": syntax error, unexpected token "}", expecting "," or ";" @1
"class A3 { static $x = [1, 2] }": syntax error, unexpected token "}", expecting "," or ";" @1
"class A4 { var $x = 1, $y = 2 }": syntax error, unexpected token "}", expecting "," or ";" @1
"trait T5 { public $x = 1 }": syntax error, unexpected token "}", expecting "," or ";" @1
"class A6 { public $f = 1 public $g; }": syntax error, unexpected token "public", expecting "," or ";" @1
1i!
