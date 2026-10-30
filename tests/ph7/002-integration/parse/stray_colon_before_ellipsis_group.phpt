--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray colon before a callee-less (...) is named first
--FILE--
<?php
$cases = [
    'echo static::f : (...);',
    'echo 1 : (...);',
    'f(1 : (...));',
    '$x = 1 : (...);',
    '[1 : (...)];',
    'switch (1) { case 1: (...); }',
    'a: (...);',
    'echo (...);',
];
$dir = sys_get_temp_dir() . '/phl-straycolon-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/ in \S+:(\d+)$/'], [' @$1', ' @$1'], $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
echo static::f : (...); => [Parse error: syntax error, unexpected token ":", expecting "," or ";" @2] 255
echo 1 : (...); => [Parse error: syntax error, unexpected token ":", expecting "," or ";" @2] 255
f(1 : (...)); => [Parse error: syntax error, unexpected token ":", expecting ")" @2] 255
$x = 1 : (...); => [Parse error: syntax error, unexpected token ":" @2] 255
[1 : (...)]; => [Parse error: syntax error, unexpected token ":", expecting "]" @2] 255
switch (1) { case 1: (...); } => [Parse error: syntax error, unexpected token "..." @2] 255
a: (...); => [Parse error: syntax error, unexpected token "..." @2] 255
echo (...); => [Parse error: syntax error, unexpected token "..." @2] 255
