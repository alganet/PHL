--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
After a comma in a property list php's grammar wants another variable
--FILE--
<?php
foreach ([
    'class A1 { public $a, 1; }',
    'class A2 { public $a, ; }',
    'class A3 { public int $a = 1, $b = 2, c; }',
    'class A4 { public $a, }',
    'class A5 { public $a, $b = 2; } $o = new A5; var_dump($o->b);',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class A1 { public $a, 1; }": syntax error, unexpected integer "1", expecting variable @1
"class A2 { public $a, ; }": syntax error, unexpected token ";", expecting variable @1
"class A3 { public int $a = 1, $b = 2, c; }": syntax error, unexpected identifier "c", expecting variable @1
"class A4 { public $a, }": syntax error, unexpected token "}", expecting variable @1
int(2)
