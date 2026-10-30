--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A static named like a closure capture is a duplicate declaration
--FILE--
<?php
$cases = [
    '$f = function () use ($a) { static $a; };',
    '$f = function () use (&$a) { static $b, $a; };',
    '$f = function () use ($a) { static $a; }; $x = ;',
    '$f = function () use ($a) { static $b = 2; return $b; }; echo $f(), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-usestatic-' . getmypid();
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
$f = function () use ($a) { static $a; }; => [Fatal error: Duplicate declaration of static variable $a @2|Stack trace:|#0 {main}] 255
$f = function () use (&$a) { static $b, $a; }; => [Fatal error: Duplicate declaration of static variable $a @2|Stack trace:|#0 {main}] 255
$f = function () use ($a) { static $a; }; $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
$f = function () use ($a) { static $b = 2; return $b; }; echo $f(), "\n"; => [Warning: Undefined variable $a @2|2] 0
