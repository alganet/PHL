--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An object operator right after yield from has no object
--FILE--
<?php
$cases = [
    'function g() { yield from ?-> (); }',
    'function g() { yield from -> 1; }',
    'function g() { yield from ?-> a; }',
    'function g() { yield from [1, 2]; } foreach (g() as $v) echo $v; echo "\\n";',
];
$dir = sys_get_temp_dir() . '/phl-yieldfrom-' . getmypid();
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
function g() { yield from ?-> (); } => [Parse error: syntax error, unexpected token "?->" @2] 255
function g() { yield from -> 1; } => [Parse error: syntax error, unexpected token "->" @2] 255
function g() { yield from ?-> a; } => [Parse error: syntax error, unexpected token "?->" @2] 255
function g() { yield from [1, 2]; } foreach (g() as $v) echo $v; echo "\n"; => [12] 0
