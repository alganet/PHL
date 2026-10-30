--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
readonly in an unbraced control body is a function name wanting its "("
--FILE--
<?php
$cases = [
    'if (1) readonly;',
    'if (1) readonly',
    'while (0) readonly $x;',
    'for (;;) readonly 1;',
    'if (1) {} else readonly;',
    'do readonly; while (0);',
    'if (1) readonly class C {}',
    '{ if (1) readonly }',
    'if (1) abstract class C {}',
    'if (1): readonly; endif;',
    'function readonly() { echo "called\n"; } if (1) readonly();',
];
$dir = sys_get_temp_dir() . '/phl-barereadonly-' . getmypid();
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
if (1) readonly; => [Parse error: syntax error, unexpected token ";", expecting "(" @2] 255
if (1) readonly => [Parse error: syntax error, unexpected end of file, expecting "(" @3] 255
while (0) readonly $x; => [Parse error: syntax error, unexpected variable "$x", expecting "(" @2] 255
for (;;) readonly 1; => [Parse error: syntax error, unexpected integer "1", expecting "(" @2] 255
if (1) {} else readonly; => [Parse error: syntax error, unexpected token ";", expecting "(" @2] 255
do readonly; while (0); => [Parse error: syntax error, unexpected token ";", expecting "(" @2] 255
if (1) readonly class C {} => [Parse error: syntax error, unexpected token "class", expecting "(" @2] 255
{ if (1) readonly } => [Parse error: syntax error, unexpected token "}", expecting "(" @2] 255
if (1) abstract class C {} => [Parse error: syntax error, unexpected token "abstract" @2] 255
if (1): readonly; endif; => [Parse error: syntax error, unexpected token ";", expecting "abstract" or "final" or "readonly" or "class" @2] 255
function readonly() { echo "called\n"; } if (1) readonly(); => [called] 0
