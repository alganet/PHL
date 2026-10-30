--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A readonly class cannot use a trait with a non-readonly property
--FILE--
<?php
$cases = [
    'trait T { public $prop; } readonly class C { use T; }',
    'trait T { public static int $s; } readonly class C { use T; }',
    'trait U { public int $q; } trait T { use U; } readonly class C { use T; }',
    'trait T { public $prop; } readonly class C { use T; } $x = ;',
    'trait T { const K = 1; public readonly int $p; function f() { return self::K; } } readonly class C { use T; } echo (new C)->f(), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-rotrait-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace('/ in \S+ on line (\d+)/', ' @$1', $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
trait T { public $prop; } readonly class C { use T; } => [Fatal error: Readonly class C cannot use trait with a non-readonly property T::$prop @2|Stack trace:|#0 {main}] 255
trait T { public static int $s; } readonly class C { use T; } => [Fatal error: Readonly class C cannot use trait with a non-readonly property T::$s @2|Stack trace:|#0 {main}] 255
trait U { public int $q; } trait T { use U; } readonly class C { use T; } => [Fatal error: Readonly class C cannot use trait with a non-readonly property T::$q @2|Stack trace:|#0 {main}] 255
trait T { public $prop; } readonly class C { use T; } $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
trait T { const K = 1; public readonly int $p; function f() { return self::K; } } readonly class C { use T; } echo (new C)->f(), "\n"; => [1] 0
