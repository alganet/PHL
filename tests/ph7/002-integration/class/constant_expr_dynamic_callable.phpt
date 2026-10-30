--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A first-class callable in a constant expression must name its function
--FILE--
<?php
$cases = [
    'const C = $foo(...);',
    'const C = (Name)(...);',
    'const C = (0)(...);',
    'class X { const C = [1, $foo(...)]; }',
    'const C = $foo(...); $x = ;',
    'const C = strlen(...); const D = "strrev"(...); echo (C)("abc"), (D)("abc"), "\\n";',
];
$dir = sys_get_temp_dir() . '/phl-dynfcc-' . getmypid();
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
const C = $foo(...); => [Fatal error: Cannot use dynamic function name in constant expression @2|Stack trace:|#0 {main}] 255
const C = (Name)(...); => [Fatal error: Cannot use dynamic function name in constant expression @2|Stack trace:|#0 {main}] 255
const C = (0)(...); => [Fatal error: Illegal function name @2|Stack trace:|#0 {main}] 255
class X { const C = [1, $foo(...)]; } => [Fatal error: Cannot use dynamic function name in constant expression @2|Stack trace:|#0 {main}] 255
const C = $foo(...); $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
const C = strlen(...); const D = "strrev"(...); echo (C)("abc"), (D)("abc"), "\n"; => [3cba] 0
