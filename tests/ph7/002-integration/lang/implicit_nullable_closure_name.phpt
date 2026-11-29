--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The implicit-nullable refusal names a closure as php names it (php deprecates; PHL removes)
--SKIPIF--
<?php if (function_exists('zend_version')) echo 'skip PHL removes what php only deprecates'; ?>
--FILE--
<?php
$cases = [
    '$f = function (string $b = null) {};',
    '$f = fn(string $b = null) => 1;',
    'class C { function m() { return function (int $x = null) {}; } }',
    'function g() { $f = static fn(int $x = null) => 1; }',
    'function f(string $b = null) {}',
];
$dir = sys_get_temp_dir() . '/phl-implnull-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/ in \S+:(\d+)$/', '/(?<=\{closure:)\S*?phl-implnull-\d+[\\\\\/]t\.php/'], [' @$1', ' @$1', 't.php'], $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
$f = function (string $b = null) {}; => [Fatal error: {closure:t.php:2}(): Cannot use null as the default for non-nullable parameter $b; write the explicit ?T type instead @2|Stack trace:|#0 {main}] 255
$f = fn(string $b = null) => 1; => [Fatal error: {closure:t.php:2}(): Cannot use null as the default for non-nullable parameter $b; write the explicit ?T type instead @2|Stack trace:|#0 {main}] 255
class C { function m() { return function (int $x = null) {}; } } => [Fatal error: {closure:C::m():2}(): Cannot use null as the default for non-nullable parameter $x; write the explicit ?T type instead @2|Stack trace:|#0 {main}] 255
function g() { $f = static fn(int $x = null) => 1; } => [Fatal error: {closure:g():2}(): Cannot use null as the default for non-nullable parameter $x; write the explicit ?T type instead @2|Stack trace:|#0 {main}] 255
function f(string $b = null) {} => [Fatal error: f(): Cannot use null as the default for non-nullable parameter $b; write the explicit ?T type instead @2|Stack trace:|#0 {main}] 255
