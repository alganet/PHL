--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
true or false beside bool, or true beside false, is a redundant union type
--FILE--
<?php
$cases = [
    'function t(): bool|false {}',
    'function t(): true|bool|int {}',
    'function t(int|bool|FALSE $x) {}',
    'class C { public bool|true $p; }',
    'function t(): true|false {}',
    'function t(): true|int|false {}',
    'function t(): bool|false|true {}',
    'function t(): int|false { return false; } var_dump(t());',
];
$dir = sys_get_temp_dir() . '/phl-boollittypes-' . getmypid();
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
function t(): bool|false {} => [Fatal error: Duplicate type false is redundant @2|Stack trace:|#0 {main}] 255
function t(): true|bool|int {} => [Fatal error: Duplicate type true is redundant @2|Stack trace:|#0 {main}] 255
function t(int|bool|FALSE $x) {} => [Fatal error: Duplicate type false is redundant @2|Stack trace:|#0 {main}] 255
class C { public bool|true $p; } => [Fatal error: Duplicate type true is redundant @2|Stack trace:|#0 {main}] 255
function t(): true|false {} => [Fatal error: Type contains both true and false, bool must be used instead @2|Stack trace:|#0 {main}] 255
function t(): true|int|false {} => [Fatal error: Type contains both true and false, bool must be used instead @2|Stack trace:|#0 {main}] 255
function t(): bool|false|true {} => [Fatal error: Duplicate type false is redundant @2|Stack trace:|#0 {main}] 255
function t(): int|false { return false; } var_dump(t()); => [bool(false)] 0
