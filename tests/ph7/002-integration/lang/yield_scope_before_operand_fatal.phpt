--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A yield outside a function is refused before a compile fatal of its own operand, and after a syntax error
--FILE--
<?php
$cases = [
    'yield from gen ( ) = $v ;',
    'yield f() = 1;',
    'yield from gen ( ) = $v ; $x = ;',
    'function g() { yield from gen() = $v; }',
];
$dir = sys_get_temp_dir() . '/phl-yieldscope-' . getmypid();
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
yield from gen ( ) = $v ; => [Fatal error: The "yield" expression can only be used inside a function @2|Stack trace:|#0 {main}] 255
yield f() = 1; => [Fatal error: The "yield" expression can only be used inside a function @2|Stack trace:|#0 {main}] 255
yield from gen ( ) = $v ; $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
function g() { yield from gen() = $v; } => [Fatal error: Can't use function return value in write context @2|Stack trace:|#0 {main}] 255
