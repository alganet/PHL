--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A token where a signature's semicolon or body belongs is php's parse error, expecting either
--FILE--
<?php
foreach ([
    'abstract class MsA { abstract protected function a() static; }',
    'interface MsI { public function f(int $x) void; }',
    'interface MsJ { public function f(int $x) fn: void; }',
    'abstract class MsB { abstract function a(): static final public const F = 2; }',
    'interface MsK { function f() 1 }',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
?>
--EXPECT--
"abstract class MsA { abstract protected function a() static; }": syntax error, unexpected token "static", expecting ";" or "{" @1
"interface MsI { public function f(int $x) void; }": syntax error, unexpected identifier "void", expecting ";" or "{" @1
"interface MsJ { public function f(int $x) fn: void; }": syntax error, unexpected token "fn", expecting ";" or "{" @1
"abstract class MsB { abstract function a(): static final public const F = 2; }": syntax error, unexpected token "final", expecting ";" or "{" @1
"interface MsK { function f() 1 }": syntax error, unexpected integer "1", expecting ";" or "{" @1
