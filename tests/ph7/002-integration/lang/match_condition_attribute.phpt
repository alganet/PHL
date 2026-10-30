--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group where a match condition would start opens only a closure
--FILE--
<?php
echo match (1) { #[A] fn() => 1 => 3, default => 4 }, "\n";
echo match (2) { 1, 2, => "two" }, "\n";
$cases = [
    '$x = match ($a) { 1, #[A] => 3, default => 4 };',
    '$x = match ($a) { #[A] => 3 };',
    '$x = match (1) { 1, 2, #[A] => 3 };',
    '$x = match ($a) { => 3 };',
];
$dir = sys_get_temp_dir() . '/phl-matchcondattr-' . getmypid();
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
4
two
$x = match ($a) { 1, #[A] => 3, default => 4 }; => [Parse error: syntax error, unexpected token "=>", expecting "function" or "fn" or "static" or "#[" @2] 255
$x = match ($a) { #[A] => 3 }; => [Parse error: syntax error, unexpected token "=>", expecting "function" or "fn" or "static" or "#[" @2] 255
$x = match (1) { 1, 2, #[A] => 3 }; => [Parse error: syntax error, unexpected token "=>", expecting "function" or "fn" or "static" or "#[" @2] 255
$x = match ($a) { => 3 }; => [Parse error: syntax error, unexpected token "=>", expecting "}" @2] 255
