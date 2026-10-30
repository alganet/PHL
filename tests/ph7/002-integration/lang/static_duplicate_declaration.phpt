--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A second static declaration of one name in a body is php's compile fatal "Duplicate declaration of static variable"
--FILE--
<?php
$cases = [
    'function f() { static $s = 1; static $s; }',
    'function f() { static $a, $a; }',
    'function f() { if (1) { static $s; } else { static $s; } }',
    'class C { function m() { static $s; static $s; } }',
    'static $s; static $s; echo "ran\n";',
    'function f() { static $s; static $s = ; }',
    'function f() { static $s, $s; } $x = ;',
    'function f() { static $S; static $s; } echo "ran\n";',
    'function f() { static $s; $g = function () { static $s; }; } echo "ran\n";',
    'static $a; function f() { static $a; } echo "ran\n";',
    'function f($s) { static $s; global $t; static $t; } echo "ran\n";',
];
$dir = sys_get_temp_dir() . '/phl-dupstatic-' . getmypid();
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
function f() { static $s = 1; static $s; } => [Fatal error: Duplicate declaration of static variable $s @2|Stack trace:|#0 {main}] 255
function f() { static $a, $a; } => [Fatal error: Duplicate declaration of static variable $a @2|Stack trace:|#0 {main}] 255
function f() { if (1) { static $s; } else { static $s; } } => [Fatal error: Duplicate declaration of static variable $s @2|Stack trace:|#0 {main}] 255
class C { function m() { static $s; static $s; } } => [Fatal error: Duplicate declaration of static variable $s @2|Stack trace:|#0 {main}] 255
static $s; static $s; echo "ran\n"; => [Fatal error: Duplicate declaration of static variable $s @2|Stack trace:|#0 {main}] 255
function f() { static $s; static $s = ; } => [Parse error: syntax error, unexpected token ";" @2] 255
function f() { static $s, $s; } $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
function f() { static $S; static $s; } echo "ran\n"; => [ran] 0
function f() { static $s; $g = function () { static $s; }; } echo "ran\n"; => [ran] 0
static $a; function f() { static $a; } echo "ran\n"; => [ran] 0
function f($s) { static $s; global $t; static $t; } echo "ran\n"; => [ran] 0
