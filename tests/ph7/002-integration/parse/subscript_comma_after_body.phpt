--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A body inside a subscript is read before the subscript comma
--FILE--
<?php
$cases = [
    '$g[fn() => = $x, 1];',
    '$g[static fn(int $x = 1, string ...$r): array => = $x, ...$r];',
    '$b[function () { $x = ; }, 2];',
    '$b[match (1) { 1 => }, 2];',
    '$b[fn() => 1, 2];',
    '$b[$a, 1];',
    '$b[[$c = ], 2];',
];
$dir = sys_get_temp_dir() . '/phl-subbody-' . getmypid();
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
$g[fn() => = $x, 1]; => [Parse error: syntax error, unexpected token "=" @2] 255
$g[static fn(int $x = 1, string ...$r): array => = $x, ...$r]; => [Parse error: syntax error, unexpected token "=" @2] 255
$b[function () { $x = ; }, 2]; => [Parse error: syntax error, unexpected token ";" @2] 255
$b[match (1) { 1 => }, 2]; => [Parse error: syntax error, unexpected token "}" @2] 255
$b[fn() => 1, 2]; => [Parse error: syntax error, unexpected token ",", expecting "]" @2] 255
$b[$a, 1]; => [Parse error: syntax error, unexpected token ",", expecting "]" @2] 255
$b[[$c = ], 2]; => [Parse error: syntax error, unexpected token "]" @2] 255
