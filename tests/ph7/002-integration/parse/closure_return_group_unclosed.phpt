--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure return type group that never closes names its stray token
--FILE--
<?php
$cases = [
    '$f = function () : ( { return 1; };',
    '$f = function () : ( A { return 1; };',
    '$f = function () : ( A & { return 1; };',
    '$f = function () use ($a) : ( A & B { return 1; };',
    '$f = function () : ( A $x { return 1; };',
    'interface A {} interface B {} $f = function () : (A&B)|null { return null; }; var_dump($f());',
];
$dir = sys_get_temp_dir() . '/phl-closgrp-' . getmypid();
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
$f = function () : ( { return 1; }; => [Parse error: syntax error, unexpected token "{" @2] 255
$f = function () : ( A { return 1; }; => [Parse error: syntax error, unexpected token "{", expecting token "&" @2] 255
$f = function () : ( A & { return 1; }; => [Parse error: syntax error, unexpected token "{" @2] 255
$f = function () use ($a) : ( A & B { return 1; }; => [Parse error: syntax error, unexpected token "{", expecting token "&" or ")" @2] 255
$f = function () : ( A $x { return 1; }; => [Parse error: syntax error, unexpected variable "$x", expecting token "&" @2] 255
interface A {} interface B {} $f = function () : (A&B)|null { return null; }; var_dump($f()); => [NULL] 0
