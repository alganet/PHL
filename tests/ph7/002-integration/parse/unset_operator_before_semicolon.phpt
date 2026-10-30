--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An operator after an unset() variable in a list a ; cuts short is named itself
--FILE--
<?php
$cases = [
    'unset($a . ;',
    'unset($a ?? ;',
    'unset($a[0], $b->c . ;',
    'unset($a[0] + ;',
    'unset($a . 1, $b ;',
    'unset($a ;',
    'unset($a, ;',
];
$dir = sys_get_temp_dir() . '/phl-unsetopsemi-' . getmypid();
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
unset($a . ; => [Parse error: syntax error, unexpected token ".", expecting "->" or "?->" or "[" @2] 255
unset($a ?? ; => [Parse error: syntax error, unexpected token "??", expecting "->" or "?->" or "[" @2] 255
unset($a[0], $b->c . ; => [Parse error: syntax error, unexpected token ".", expecting "->" or "?->" or "[" @2] 255
unset($a[0] + ; => [Parse error: syntax error, unexpected token "+", expecting "->" or "?->" or "[" @2] 255
unset($a . 1, $b ; => [Parse error: syntax error, unexpected token ".", expecting "->" or "?->" or "[" @2] 255
unset($a ; => [Parse error: syntax error, unexpected token ";", expecting "->" or "?->" or "[" @2] 255
unset($a, ; => [Parse error: syntax error, unexpected token ";", expecting ")" @2] 255
