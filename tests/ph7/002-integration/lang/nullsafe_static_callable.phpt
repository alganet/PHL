--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A first-class callable whose class operand holds a nullsafe `?->` is no short-circuited chain: only a method's object is refused
--FILE--
<?php
class K { public static $s = 'K'; const C = 'K'; public static function f() { return 'f'; } }
class H { public $b = 'K'; }
$a = new H;
$f = $a?->b::f(...);
echo $f(), "\n";
$g = $a?->b::C::f(...);
echo $g(), "\n";
$n = null;
try {
    $h = $n?->b::f(...);
} catch (Error $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}
foreach (['$x = $a?->b::f()->g(...);', '$x = $a?->b->f(...);', '$x = $a?->b::$s->f(...);'] as $src) {
    $dir = sys_get_temp_dir() . '/phl-nsfcc-' . getmypid();
    @mkdir($dir);
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -l ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out);
    foreach ($out as $line) {
        if (preg_match('/(Fatal error|Parse error): +(.*) in \S+ on line (\d+)/', $line, $m)) {
            echo $m[1], ": ", $m[2], "\n";
            break;
        }
    }
    unlink("$dir/t.php");
    rmdir($dir);
}
--EXPECT--
f
f
Fatal error: Cannot combine nullsafe operator with Closure creation
Fatal error: Cannot combine nullsafe operator with Closure creation
Fatal error: Cannot combine nullsafe operator with Closure creation
