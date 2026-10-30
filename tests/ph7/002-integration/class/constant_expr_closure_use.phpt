--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure in a constant expression may not capture by use
--FILE--
<?php
$cases = [
    'const C = static function () use ($foo) {};',
    'class X { const C = static function &() use ($foo) {}; }',
    'const C = static function () use ($foo) {}; $x = ;',
    'const C = static function () { return 1; }; echo (C)(), "\\n";',
];
$dir = sys_get_temp_dir() . '/phl-constuse-' . getmypid();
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
const C = static function () use ($foo) {}; => [Fatal error: Cannot use(...) variables in constant expression @2|Stack trace:|#0 {main}] 255
class X { const C = static function &() use ($foo) {}; } => [Fatal error: Cannot use(...) variables in constant expression @2|Stack trace:|#0 {main}] 255
const C = static function () use ($foo) {}; $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
const C = static function () { return 1; }; echo (C)(), "\n"; => [1] 0
