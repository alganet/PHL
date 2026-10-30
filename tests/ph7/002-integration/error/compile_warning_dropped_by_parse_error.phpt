--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A compile-time warning or deprecation is not said when a parse error follows it in the file; a scanner warning still is
--FILE--
<?php
$cases = [
    'use A; $x = ;',
    'function f($a = 1, $b) { } $x = ;',
    'declare(foo=1); $x = ;',
    'switch (1) { case 1: continue; } $x = ;',
    '$a = "\400"; $x = ;',
    'use A; function f($a = 1, $b) { } echo "ran\n";',
];
$dir = sys_get_temp_dir() . '/phl-helddiag-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 -d error_reporting=-1 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace('/ in \S+ on line (\d+)/', ' @$1', $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
use A; $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
function f($a = 1, $b) { } $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
declare(foo=1); $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
switch (1) { case 1: continue; } $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
$a = "\400"; $x = ; => [Warning: Octal escape sequence overflow \400 is greater than \377 @2|Parse error: syntax error, unexpected token ";" @2] 255
use A; function f($a = 1, $b) { } echo "ran\n"; => [Warning: The use statement with non-compound name 'A' has no effect @2|Deprecated: f(): Optional parameter $a declared before required parameter $b is implicitly treated as a required parameter @2|ran] 0
