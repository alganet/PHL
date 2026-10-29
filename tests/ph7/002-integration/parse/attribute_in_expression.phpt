--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group inside an expression opens only a closure; anywhere else it is a parse error, not ignored
--FILE--
<?php
foreach ([
    'echo #[A] 1;',
    '$a = [1, #[A] $q];',
    '$x = #[A] new class {};',
    '$x = #[A] static $y;',
    'f(1, #[A] );',
    '$x = #[A];',
    '$x = 1 #[A];',
    "f(1\n#[A]);",
    '$x = [1 #[A] ];',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
#[Attribute]
class A {}
$f = #[A] fn() => 1;
$g = #[A] #[A] static function () { return 2; };
$o = new #[A] class { public $v = 3; };
$h = [#[A] fn(#[A] $p) => $p];
echo $f(), $g(), $o->v, $h[0](4), "\n";
echo count((new ReflectionFunction($g))->getAttributes()), "\n";
--EXPECT--
"echo #[A] 1;": syntax error, unexpected integer "1", expecting "function" or "fn" or "static" or "#[" @1
"$a = [1, #[A] $q];": syntax error, unexpected variable "$q", expecting "function" or "fn" or "static" or "#[" @1
"$x = #[A] new class {};": syntax error, unexpected token "new", expecting "function" or "fn" or "static" or "#[" @1
"$x = #[A] static $y;": syntax error, unexpected variable "$y", expecting "function" or "fn" @1
"f(1, #[A] );": syntax error, unexpected token ")", expecting "function" or "fn" or "static" or "#[" @1
"$x = #[A];": syntax error, unexpected token ";", expecting "function" or "fn" or "static" or "#[" @1
"$x = 1 #[A];": syntax error, unexpected token "#[" @1
"f(1\n#[A]);": syntax error, unexpected token "#[", expecting ")" @2
"$x = [1 #[A] ];": syntax error, unexpected token "#[", expecting "]" @1
1234
2
