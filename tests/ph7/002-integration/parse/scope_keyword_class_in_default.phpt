--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
self::class, parent::class or static::class in a named function's parameter default is a compile error
--FILE--
<?php
$cases = [
    'function f($x = self::class) {} echo "not reached\n";',
    'function f($x = parent::class) {} echo "not reached\n";',
    'function f($x = static::class) {} echo "not reached\n";',
    'function f($x = [1, SELF::class]) {} echo "not reached\n";',
    'function f($x = self::class . "!") {} echo "not reached\n";',
    'class A { function m() { function inner($x = self::class) {} } } echo "not reached\n";',
    'function f($x = self::X) {} echo "compiled\n";',
    '$c = function ($x = self::class) {}; echo "compiled\n";',
    'trait T { function m($x = self::class) {} } echo "compiled\n";',
    'class B { function m($x = self::class) { return $x; } } echo (new B)->m(), "\n";',
    'class C { function m($x = static::class) {} }',
];
$dir = sys_get_temp_dir() . '/phl-scopedef-' . getmypid();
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
function f($x = self::class) {} echo "not reached\n"; => [Fatal error: Cannot use "self" when no class scope is active @2|Stack trace:|#0 {main}] 255
function f($x = parent::class) {} echo "not reached\n"; => [Fatal error: Cannot use "parent" when no class scope is active @2|Stack trace:|#0 {main}] 255
function f($x = static::class) {} echo "not reached\n"; => [Fatal error: Cannot use "static" when no class scope is active @2|Stack trace:|#0 {main}] 255
function f($x = [1, SELF::class]) {} echo "not reached\n"; => [Fatal error: Cannot use "self" when no class scope is active @2|Stack trace:|#0 {main}] 255
function f($x = self::class . "!") {} echo "not reached\n"; => [Fatal error: Cannot use "self" when no class scope is active @2|Stack trace:|#0 {main}] 255
class A { function m() { function inner($x = self::class) {} } } echo "not reached\n"; => [Fatal error: Cannot use "self" when no class scope is active @2|Stack trace:|#0 {main}] 255
function f($x = self::X) {} echo "compiled\n"; => [compiled] 0
$c = function ($x = self::class) {}; echo "compiled\n"; => [compiled] 0
trait T { function m($x = self::class) {} } echo "compiled\n"; => [compiled] 0
class B { function m($x = self::class) { return $x; } } echo (new B)->m(), "\n"; => [B] 0
class C { function m($x = static::class) {} } => [Fatal error: static::class cannot be used for compile-time class name resolution @2|Stack trace:|#0 {main}] 255
