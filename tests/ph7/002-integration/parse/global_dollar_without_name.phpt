--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A global with a $ and no name is a syntax error, not a warning
--FILE--
<?php
$g = 1;
function f() { global $g, ${"g"}; return $g; }
echo f(), "\n";
$cases = [
    'function f() { global $ ; }',
    'global $;',
    'function f() { global $a, $ ; }',
    'function f() { global $ , $a; }',
];
$dir = sys_get_temp_dir() . '/phl-globalnoname-' . getmypid();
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
function f() { global $ ; } => [Parse error: syntax error, unexpected token ";", expecting variable or "{" or "$" @2] 255
global $; => [Parse error: syntax error, unexpected token ";", expecting variable or "{" or "$" @2] 255
function f() { global $a, $ ; } => [Parse error: syntax error, unexpected token ";", expecting variable or "{" or "$" @2] 255
function f() { global $ , $a; } => [Parse error: syntax error, unexpected token ",", expecting variable or "{" or "$" @2] 255
