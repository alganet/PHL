--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure return type cannot start with the readonly keyword
--FILE--
<?php
$cases = [
    '$f = function (): readonly int {};',
    '$f = function ($a) use ($b): readonly {};',
    '$f = function (): ?readonly {};',
    '$f = function (): int|readonly {};',
    'namespace readonly; class X {} $f = function (): \readonly\X { return new X; }; echo get_class($f()), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-closurero-' . getmypid();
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
$f = function (): readonly int {}; => [Parse error: syntax error, unexpected token "readonly" @2] 255
$f = function ($a) use ($b): readonly {}; => [Parse error: syntax error, unexpected token "readonly" @2] 255
$f = function (): ?readonly {}; => [Parse error: syntax error, unexpected token "readonly" @2] 255
$f = function (): int|readonly {}; => [Parse error: syntax error, unexpected token "readonly" @2] 255
namespace readonly; class X {} $f = function (): \readonly\X { return new X; }; echo get_class($f()), "\n"; => [readonly\X] 0
