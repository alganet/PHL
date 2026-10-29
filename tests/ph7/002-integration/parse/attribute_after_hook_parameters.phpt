--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group after a hook's parameter list is named wanting its body
--FILE--
<?php
foreach ([
    'class P { public $p { set ( $v ) #[A] { } } }',
    'class P { public $p { set ( $v ) #[A] => 1 ; } }',
    'class P { public $p { set ( $v ) #[A] ; } }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class P { public $p { set ( $v ) #[A] { } } }": syntax error, unexpected token "#[", expecting "=>" or ";" or "{" @1
"class P { public $p { set ( $v ) #[A] => 1 ; } }": syntax error, unexpected token "#[", expecting "=>" or ";" or "{" @1
"class P { public $p { set ( $v ) #[A] ; } }": syntax error, unexpected token "#[", expecting "=>" or ";" or "{" @1
