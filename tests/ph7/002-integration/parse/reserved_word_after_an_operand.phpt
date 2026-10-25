--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word right after an operand is named before anything it would open
--FILE--
<?php
foreach ([
    'class A1 { private ?int $p = null public function m($x) { return $x; } }',
    'class B2 { const C = 1 public $x; }',
    'echo 1 if;',
    'f($a list);',
    '$x = $a as $b;',
    '$a = 1; $b = 0; var_dump($a and $b, $a or $b, $a xor $b, new ArrayObject instanceof Countable);',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class A1 { private ?int $p = null public function m($x) { return $x; } }": syntax error, unexpected token "public", expecting "," or ";" @1
"class B2 { const C = 1 public $x; }": syntax error, unexpected token "public", expecting "," or ";" @1
"echo 1 if;": syntax error, unexpected token "if", expecting "," or ";" @1
"f($a list);": syntax error, unexpected token "list", expecting ")" @1
"$x = $a as $b;": syntax error, unexpected token "as" @1
bool(false)
bool(true)
bool(true)
bool(true)
