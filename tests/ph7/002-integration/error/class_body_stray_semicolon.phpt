--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A semicolon in a class body only ends the member before it; a stray one is a parse error expecting "function"
--FILE--
<?php
trait T {}
$bodies = [
    "\n;\npublic \$x;",
    "public \$x;\n;",
    "public \$x; ;",
    "const X = 1;;",
    "function f() {};",
    "function f() { if (1) {}; }\n;",
    "public \$x { get => 1; };",
    "use T;;",
    "use T { };",
    "public \$f = static function () { return 1; };\npublic \$g = 2;",
    "function f() { return new class { public \$a = 1; }; }\npublic \$h = 3;",
    "use T { }\nuse T;\nfunction f() { return 4; }",
];
foreach ($bodies as $i => $body) {
    try {
        eval("abstract class A$i {\n$body\n}");
        echo "compiled\n";
    } catch (ParseError $e) {
        echo $e->getMessage(), ' @', $e->getLine(), "\n";
    }
}
?>
--EXPECT--
syntax error, unexpected token ";", expecting "function" @3
syntax error, unexpected token ";", expecting "function" @3
syntax error, unexpected token ";", expecting "function" @2
syntax error, unexpected token ";", expecting "function" @2
syntax error, unexpected token ";", expecting "function" @2
syntax error, unexpected token ";", expecting "function" @3
syntax error, unexpected token ";", expecting "function" @2
syntax error, unexpected token ";", expecting "function" @2
syntax error, unexpected token ";", expecting "function" @2
compiled
compiled
compiled
