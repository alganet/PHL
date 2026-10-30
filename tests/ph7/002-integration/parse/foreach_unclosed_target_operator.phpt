--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An operator after the target of an unclosed foreach head is named itself
--FILE--
<?php
$cases = [
    'foreach ($a as $v + 1 {}',
    'foreach ($a as $k => &$v & {}',
    'foreach ($a as $o->p ? {}',
    'foreach ($a as $v[0] = {}',
    'foreach ($a as list($x, $y) ? {}',
    'foreach ($a as $k => list($x) ? {}',
    'foreach ($a as $k => $v {}',
];
$dir = sys_get_temp_dir() . '/phl-foreachtargetop-' . getmypid();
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
foreach ($a as $v + 1 {} => [Parse error: syntax error, unexpected token "+", expecting "->" or "?->" or "[" @2] 255
foreach ($a as $k => &$v & {} => [Parse error: syntax error, unexpected token "&", expecting "->" or "?->" or "[" @2] 255
foreach ($a as $o->p ? {} => [Parse error: syntax error, unexpected token "?", expecting "->" or "?->" or "[" @2] 255
foreach ($a as $v[0] = {} => [Parse error: syntax error, unexpected token "=", expecting "->" or "?->" or "[" @2] 255
foreach ($a as list($x, $y) ? {} => [Parse error: syntax error, unexpected token "?", expecting "=>" or ")" @2] 255
foreach ($a as $k => list($x) ? {} => [Parse error: syntax error, unexpected token "?", expecting ")" @2] 255
foreach ($a as $k => $v {} => [Parse error: syntax error, unexpected token "{", expecting "->" or "?->" or "[" @2] 255
