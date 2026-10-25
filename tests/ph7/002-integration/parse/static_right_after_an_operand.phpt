--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `static` right after an operand is named itself
--FILE--
<?php
foreach ([
    '$g static = function () {};',
    '$g static::x;',
    'echo $a static;',
    'return $a static;',
    '$x = static;',
    'class C { static $s = 1; static function m() { return new static; } function n() { return $this instanceof static && static::$s; } } var_dump((new C)->n(), get_class(C::m()));',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$g static = function () {};": syntax error, unexpected token "static" @1
"$g static::x;": syntax error, unexpected token "static" @1
"echo $a static;": syntax error, unexpected token "static", expecting "," or ";" @1
"return $a static;": syntax error, unexpected token "static", expecting ";" @1
"$x = static;": syntax error, unexpected token ";", expecting "::" @1
bool(true)
string(1) "C"
