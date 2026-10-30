--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unclosed braced member name is read before the semicolon it runs into
--FILE--
<?php
$cases = [
    '$o->{ : 1;',
    '$o->{ $a $b ;',
    'echo $o->{ : ;',
    '$o::{ : 1;',
    '$o->{ 1 + ;',
    '$o->{ 1 ;',
    '$o->{ $a ;',
];
$dir = sys_get_temp_dir() . '/phl-bracename-' . getmypid();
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
$o->{ : 1; => [Parse error: syntax error, unexpected token ":" @2] 255
$o->{ $a $b ; => [Parse error: syntax error, unexpected variable "$b" @2] 255
echo $o->{ : ; => [Parse error: syntax error, unexpected token ":" @2] 255
$o::{ : 1; => [Parse error: syntax error, unexpected token ":" @2] 255
$o->{ 1 + ; => [Parse error: syntax error, unexpected token ";" @2] 255
$o->{ 1 ; => [Parse error: syntax error, unexpected token ";" @2] 255
$o->{ $a ; => [Parse error: syntax error, unexpected token ";" @2] 255
