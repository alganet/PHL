--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A comma in a subscript after an operator owed its operand wants nothing listed
--FILE--
<?php
$cases = [
    'echo $f[0 . , 1];',
    'echo $f[0 ?? ,',
    'echo $f[$a and , 1];',
    'unset($a[0 | , $b);',
    'echo $f[0 , 1];',
    'echo $f[$a++ , 1];',
];
$dir = sys_get_temp_dir() . '/phl-subscriptcommaowed-' . getmypid();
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
echo $f[0 . , 1]; => [Parse error: syntax error, unexpected token "," @2] 255
echo $f[0 ?? , => [Parse error: syntax error, unexpected token "," @2] 255
echo $f[$a and , 1]; => [Parse error: syntax error, unexpected token "," @2] 255
unset($a[0 | , $b); => [Parse error: syntax error, unexpected token "," @2] 255
echo $f[0 , 1]; => [Parse error: syntax error, unexpected token ",", expecting "]" @2] 255
echo $f[$a++ , 1]; => [Parse error: syntax error, unexpected token ",", expecting "]" @2] 255
