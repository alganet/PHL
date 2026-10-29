--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A generator's return type is judged before its body compiles, and a parse error in the body still takes its place
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phl-gen-rt-' . getmypid();
@mkdir($dir);
foreach ([
    "function g() : int {\n    f() = 2;\n    yield 1;\n}",
    "function &g() : from {\n    yield 1;\n    yield A[3];\n}",
    "\$f = function () : int {\n    f() = 2;\n    yield 1;\n};",
    "function g() : int {\n    yield 1;\n    \$x = 1 = 2;\n}",
    "function g() : Generator {\n    f() = 2;\n    yield 1;\n}",
    "function g() : void {\n    \$o->yield();\n    A::yield();\n    f() = 2;\n}",
] as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -l ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out);
    foreach ($out as $line) {
        if (preg_match('/(Fatal error|Parse error): +(.*) in \S+ on line (\d+)/', $line, $m)) {
            echo $m[1], ": ", $m[2], " @", $m[3], "\n";
            break;
        }
    }
}
unlink("$dir/t.php");
rmdir($dir);
--EXPECT--
Fatal error: Generator return type must be a supertype of Generator, int given @2
Fatal error: Generator return type must be a supertype of Generator, from given @2
Fatal error: Generator return type must be a supertype of Generator, int given @2
Parse error: syntax error, unexpected token "=" @4
Fatal error: Can't use function return value in write context @3
Fatal error: Can't use function return value in write context @5
