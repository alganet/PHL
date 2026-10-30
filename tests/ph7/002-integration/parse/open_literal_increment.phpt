--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An increment in an array literal a ; cuts short is named as php reads it
--FILE--
<?php
$cases = [
    '$x = [1, 2 ++ ;',
    '$x = ["k" => 2 ++ ;',
    '$x = array(1, 2 ++ ;',
    '$a = [1, [3, 4] ++ ;',
    '$x = [1, 2 + ;',
    '$x = [1 2 ;',
    '$x = [1, 2 ;',
    '$x = [$a ++ ;',
    '$x = ["k" => $v[0] -- ;',
    '$x = [1, ++ ;',
];
$dir = sys_get_temp_dir() . '/phl-unclosedlitprobe-' . getmypid();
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
$x = [1, 2 ++ ; => [Parse error: syntax error, unexpected token "++", expecting "]" @2] 255
$x = ["k" => 2 ++ ; => [Parse error: syntax error, unexpected token "++", expecting "]" @2] 255
$x = array(1, 2 ++ ; => [Parse error: syntax error, unexpected token "++", expecting ")" @2] 255
$a = [1, [3, 4] ++ ; => [Parse error: syntax error, unexpected token "++", expecting "]" @2] 255
$x = [1, 2 + ; => [Parse error: syntax error, unexpected token ";" @2] 255
$x = [1 2 ; => [Parse error: syntax error, unexpected integer "2", expecting "]" @2] 255
$x = [1, 2 ; => [Parse error: syntax error, unexpected token ";", expecting "]" @2] 255
$x = [$a ++ ; => [Parse error: syntax error, unexpected token ";", expecting "]" @2] 255
$x = ["k" => $v[0] -- ; => [Parse error: syntax error, unexpected token ";", expecting "]" @2] 255
$x = [1, ++ ; => [Parse error: syntax error, unexpected token ";" @2] 255
