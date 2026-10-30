--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A lone namespace separator opening a statement is named with the statement position's tail
--FILE--
<?php
$cases = [
    '\ class A {}',
    'echo 1; \ echo 2;',
    'namespace A; \ B;',
    '\ \A;',
    'switch (1) { \ }',
    'function f() { \ return 1; }',
    'namespace A { \ }',
    'echo \strlen("ab"), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-lonebackslash-' . getmypid();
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
\ class A {} => [Parse error: syntax error, unexpected token "\", expecting end of file @2] 255
echo 1; \ echo 2; => [Parse error: syntax error, unexpected token "\", expecting end of file @2] 255
namespace A; \ B; => [Parse error: syntax error, unexpected token "\", expecting end of file @2] 255
\ \A; => [Parse error: syntax error, unexpected token "\", expecting end of file @2] 255
switch (1) { \ } => [Parse error: syntax error, unexpected token "\", expecting "case" or "default" or "}" @2] 255
function f() { \ return 1; } => [Parse error: syntax error, unexpected token "\" @2] 255
namespace A { \ } => [Parse error: syntax error, unexpected token "\" @2] 255
echo \strlen("ab"), "\n"; => [2] 0
