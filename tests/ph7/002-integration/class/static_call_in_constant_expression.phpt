--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A call through static:: in a constant is an invalid operation; its first-class callable form refuses "static"
--FILE--
<?php
$cases = [
    'class Foo { public const C = static::m(...); }',
    'class Foo { function m($a = static::m(...)) {} }',
    'class Foo { public $p = [static::m(...)]; }',
    'class Foo { public const C = static::{"m"}(...); }',
    'class Foo { public const C = static::$f(...); }',
    'class Foo { public const C = static::m(); }',
    'class Foo { public const C = static::$f(); }',
    'class Foo { public const C = static::{"m"}(); }',
    'class Foo { public const C = static::X; }',
];
$dir = sys_get_temp_dir() . '/phl-static-fcc-' . getmypid();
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
class Foo { public const C = static::m(...); } => [Fatal error: "static" is not allowed in compile-time constants @2|Stack trace:|#0 {main}] 255
class Foo { function m($a = static::m(...)) {} } => [Fatal error: "static" is not allowed in compile-time constants @2|Stack trace:|#0 {main}] 255
class Foo { public $p = [static::m(...)]; } => [Fatal error: "static" is not allowed in compile-time constants @2|Stack trace:|#0 {main}] 255
class Foo { public const C = static::{"m"}(...); } => [Fatal error: "static" is not allowed in compile-time constants @2|Stack trace:|#0 {main}] 255
class Foo { public const C = static::$f(...); } => [Fatal error: "static" is not allowed in compile-time constants @2|Stack trace:|#0 {main}] 255
class Foo { public const C = static::m(); } => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
class Foo { public const C = static::$f(); } => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
class Foo { public const C = static::{"m"}(); } => [Fatal error: Constant expression contains invalid operations @2|Stack trace:|#0 {main}] 255
class Foo { public const C = static::X; } => [Fatal error: "static::" is not allowed in compile-time constants @2|Stack trace:|#0 {main}] 255
