--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A qualified reserved name as a parameter type is php's compile fatal, not a syntax error
--FILE--
<?php
$cases = [
    'function f(\int $a) {}',
    'function f(namespace\int $a) {}',
    'function f(?\string $a) {}',
    'function f(\mixed $a) {}',
    'function f(\self $a) {}',
    'function f(\Foo\int $a) {}',
    'function f(\array $a) {}',
    'namespace bar; function g(\bar\int $a) {}',
    'function f(\int $a) {} $x = ;',
];
$dir = sys_get_temp_dir() . '/phl-qual-param-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/ in \S+:(\d+)$/'], [' @$1', ' @$1'], $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
function f(\int $a) {} => [Fatal error: Type declaration 'int' must be unqualified @2|Stack trace:|#0 {main}] 255
function f(namespace\int $a) {} => [Fatal error: Type declaration 'int' must be unqualified @2|Stack trace:|#0 {main}] 255
function f(?\string $a) {} => [Fatal error: Type declaration 'string' must be unqualified @2|Stack trace:|#0 {main}] 255
function f(\mixed $a) {} => [Fatal error: Type declaration 'mixed' must be unqualified @2|Stack trace:|#0 {main}] 255
function f(\self $a) {} => [Fatal error: '\self' is an invalid class name @2|Stack trace:|#0 {main}] 255
function f(\Foo\int $a) {} => [Fatal error: Cannot use "Foo\int" as a type name as it is reserved @2|Stack trace:|#0 {main}] 255
function f(\array $a) {} => [Fatal error: Cannot use "array" as a type name as it is reserved @2|Stack trace:|#0 {main}] 255
namespace bar; function g(\bar\int $a) {} => [Fatal error: Cannot use "bar\int" as a type name as it is reserved @2|Stack trace:|#0 {main}] 255
function f(\int $a) {} $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
