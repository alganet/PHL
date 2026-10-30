--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unclosed foreach head names the token its target cannot go on with
--FILE--
<?php
$cases = [
    'foreach ($a as $k => $v X { }',
    'foreach ($a as $v 1 { }',
    'foreach ($a as $k X => $v { }',
    'foreach ($a as $k => $v->p[1]->{"x"} self { }',
    'foreach ($a as $k => &$v $x { }',
    'foreach ($a as [$v] fn { }',
    'foreach ($a as list($v) X { }',
    'foreach ($a as $k => list($v) X { }',
    'foreach ($a as $k => $v => { }',
    'foreach ($a as $k => $v as { }',
    'foreach ($a as $v X ) { }',
    'foreach ($a as $k => { }',
    'foreach ([1] as $k => $v) { echo "ran\n"; }',
];
$dir = sys_get_temp_dir() . '/phl-fetgt-' . getmypid();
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
foreach ($a as $k => $v X { } => [Parse error: syntax error, unexpected identifier "X", expecting "->" or "?->" or "[" @2] 255
foreach ($a as $v 1 { } => [Parse error: syntax error, unexpected integer "1", expecting "->" or "?->" or "[" @2] 255
foreach ($a as $k X => $v { } => [Parse error: syntax error, unexpected identifier "X", expecting "->" or "?->" or "[" @2] 255
foreach ($a as $k => $v->p[1]->{"x"} self { } => [Parse error: syntax error, unexpected identifier "self", expecting "->" or "?->" or "[" @2] 255
foreach ($a as $k => &$v $x { } => [Parse error: syntax error, unexpected variable "$x", expecting "->" or "?->" or "[" @2] 255
foreach ($a as [$v] fn { } => [Parse error: syntax error, unexpected token "fn", expecting "->" or "?->" or "[" @2] 255
foreach ($a as list($v) X { } => [Parse error: syntax error, unexpected identifier "X", expecting "=>" or ")" @2] 255
foreach ($a as $k => list($v) X { } => [Parse error: syntax error, unexpected identifier "X", expecting ")" @2] 255
foreach ($a as $k => $v => { } => [Parse error: syntax error, unexpected token "=>", expecting ")" @2] 255
foreach ($a as $k => $v as { } => [Parse error: syntax error, unexpected token "as", expecting "->" or "?->" or "[" @2] 255
foreach ($a as $v X ) { } => [Parse error: syntax error, unexpected identifier "X", expecting "->" or "?->" or "[" @2] 255
foreach ($a as $k => { } => [Parse error: syntax error, unexpected token "{" @2] 255
foreach ([1] as $k => $v) { echo "ran\n"; } => [ran] 0
