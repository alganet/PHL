--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A dynamic class constant fetch with a variable in its braces is no write target
--FILE--
<?php
class C { const A = 1; public static $A = 2; }
$p = "A";
echo C::{$p}, " ", C::${$p}, "\n";
C::${$p} = 5;
C::$$p += 1;
echo C::$A, "\n";
$cases = [
    'class C { const A = 1; } $p = "A"; C::{$p} = 5;',
    '$o::{$p} = 2;',
    'C::{$p} .= "x";',
    '$x = C::{$p} = 1;',
    'f(C::{$p} = 1);',
    'C::{$p}++;',
];
$dir = sys_get_temp_dir() . '/phl-dynconstwrite-' . getmypid();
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
1 2
6
class C { const A = 1; } $p = "A"; C::{$p} = 5; => [Parse error: syntax error, unexpected token "=" @2] 255
$o::{$p} = 2; => [Parse error: syntax error, unexpected token "=" @2] 255
C::{$p} .= "x"; => [Parse error: syntax error, unexpected token ".=" @2] 255
$x = C::{$p} = 1; => [Parse error: syntax error, unexpected token "=" @2] 255
f(C::{$p} = 1); => [Parse error: syntax error, unexpected token "=", expecting ")" @2] 255
C::{$p}++; => [Parse error: syntax error, unexpected token "++" @2] 255
