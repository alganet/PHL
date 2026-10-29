--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property hook's name is an identifier, never a reserved word
--FILE--
<?php
foreach ([
    'class H { public $p { new; } }',
    'class H { public $p { get { return 1; } fn set ( $v ) { } } }',
    'class H { public $p { class; } }',
    'class H { public $p { get => 1; match => 2; } }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class H { public $p { new; } }": syntax error, unexpected token "new", expecting identifier @1
"class H { public $p { get { return 1; } fn set ( $v ) { } } }": syntax error, unexpected token "fn", expecting identifier @1
"class H { public $p { class; } }": syntax error, unexpected token "class", expecting identifier @1
"class H { public $p { get => 1; match => 2; } }": syntax error, unexpected token "match", expecting identifier @1
