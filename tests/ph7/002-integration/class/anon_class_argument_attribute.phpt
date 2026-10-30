--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group where an anonymous class argument would start opens only a closure
--FILE--
<?php
$o = new class(#[A] fn() => 1) { function __construct(public $f) {} };
echo ($o->f)(), "\n";
$cases = [
    '$o = new class(#[A]) {};',
    '$o = new class(1, #[A]) {};',
    '$o = new class(1 2, #[A]) {};',
];
$dir = sys_get_temp_dir() . '/phl-anonargattr-' . getmypid();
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
1
$o = new class(#[A]) {}; => [Parse error: syntax error, unexpected token ")", expecting "function" or "fn" or "static" or "#[" @2] 255
$o = new class(1, #[A]) {}; => [Parse error: syntax error, unexpected token ")", expecting "function" or "fn" or "static" or "#[" @2] 255
$o = new class(1 2, #[A]) {}; => [Parse error: syntax error, unexpected integer "2", expecting ")" @2] 255
