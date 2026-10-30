--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty group before the cut of an unclosed brace is the error php names
--FILE--
<?php
$cases = [
    'A :: { ( ) ;',
    '$a -> { ( ) ;',
    'class C { function f() { parent :: { ( ) ; } }',
    '$x = [ fn() => 1 ;',
    '$x = [ array() ;',
    'class C { const K = 5; } $k = "K"; echo C::{$k}, "\n";',
];
$dir = sys_get_temp_dir() . '/phl-emptygrp-' . getmypid();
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
A :: { ( ) ; => [Parse error: syntax error, unexpected token ")" @2] 255
$a -> { ( ) ; => [Parse error: syntax error, unexpected token ")" @2] 255
class C { function f() { parent :: { ( ) ; } } => [Parse error: syntax error, unexpected token ")" @2] 255
$x = [ fn() => 1 ; => [Parse error: syntax error, unexpected token ";", expecting "]" @2] 255
$x = [ array() ; => [Parse error: syntax error, unexpected token ";", expecting "]" @2] 255
class C { const K = 5; } $k = "K"; echo C::{$k}, "\n"; => [5] 0
