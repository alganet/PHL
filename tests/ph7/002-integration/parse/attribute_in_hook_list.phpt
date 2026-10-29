--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group after a hook's name, or before the hook list's `}`, is php's parse error
--FILE--
<?php
foreach ([
    'class H1 { public $p { get #[A] => 1; } }',
    'class H2 { public $p { set #[A] ( $v ) {} } }',
    'class H3 { public $p { get => 1; #[A] } }',
    'class H4 { public $p { #[A] } }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
#[Attribute]
class A {}
class K { public $p { #[A] get => 7; } }
echo (new K)->p, "\n";
--EXPECT--
"class H1 { public $p { get #[A] => 1; } }": syntax error, unexpected token "#[", expecting "=>" or ";" or "{" @1
"class H2 { public $p { set #[A] ( $v ) {} } }": syntax error, unexpected token "#[", expecting "=>" or ";" or "{" @1
"class H3 { public $p { get => 1; #[A] } }": syntax error, unexpected token "}", expecting identifier @1
"class H4 { public $p { #[A] } }": syntax error, unexpected token "}", expecting identifier @1
7
