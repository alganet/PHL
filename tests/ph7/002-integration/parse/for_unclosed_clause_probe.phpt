--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unclosed for head names the token its clause expression cannot take, before the brace
--FILE--
<?php
$cases = [
    'for ($i = 0; $i < 2; $i++ = {}',
    'for ($i = 0; $i < 2; $i++ int {}',
    'for ($i = 0; $i < 2; $i++ $j {}',
    'for ($i = 0; $i < 2; $i++ -> {}',
    'for ($i = 0; $i++ :: {}',
    'for ($i = 0; $i < 2; $i + {}',
    'for ($i = 0; $i < 2; $i++, {}',
    'for ($i = 0; $i < 2; $i++ {}',
];
$dir = sys_get_temp_dir() . '/phl-forclauseprobe-' . getmypid();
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
for ($i = 0; $i < 2; $i++ = {} => [Parse error: syntax error, unexpected token "=", expecting ")" @2] 255
for ($i = 0; $i < 2; $i++ int {} => [Parse error: syntax error, unexpected identifier "int", expecting ")" @2] 255
for ($i = 0; $i < 2; $i++ $j {} => [Parse error: syntax error, unexpected variable "$j", expecting ")" @2] 255
for ($i = 0; $i < 2; $i++ -> {} => [Parse error: syntax error, unexpected token "->", expecting ")" @2] 255
for ($i = 0; $i++ :: {} => [Parse error: syntax error, unexpected token "::", expecting ";" @2] 255
for ($i = 0; $i < 2; $i + {} => [Parse error: syntax error, unexpected token "{" @2] 255
for ($i = 0; $i < 2; $i++, {} => [Parse error: syntax error, unexpected token "{" @2] 255
for ($i = 0; $i < 2; $i++ {} => [Parse error: syntax error, unexpected token "{", expecting ")" @2] 255
