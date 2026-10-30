--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An argument-order fatal is raised at its argument, after the arguments before it compiled
--FILE--
<?php
$cases = [
    'f(yield 1, b: 2, 3);',
    '$x = new A(yield 1, b: 2, ...$c);',
    '$o->m(1, b: yield 2, ...$c);',
    'f(b: 2, 3, yield 1);',
    'f(b: 2, ...$c, yield 1);',
    'f(...$c, 1, yield 2);',
    'f(yield 1, x: ...$a);',
    'function g() { f(a: 1, 2); }',
    'function f(...$a) { var_dump(count($a)); } f(1, 2, x: 3);',
];
$dir = sys_get_temp_dir() . '/phl-argorder-' . getmypid();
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
f(yield 1, b: 2, 3); => [Fatal error: The "yield" expression can only be used inside a function @2|Stack trace:|#0 {main}] 255
$x = new A(yield 1, b: 2, ...$c); => [Fatal error: The "yield" expression can only be used inside a function @2|Stack trace:|#0 {main}] 255
$o->m(1, b: yield 2, ...$c); => [Fatal error: The "yield" expression can only be used inside a function @2|Stack trace:|#0 {main}] 255
f(b: 2, 3, yield 1); => [Fatal error: Cannot use positional argument after named argument @2|Stack trace:|#0 {main}] 255
f(b: 2, ...$c, yield 1); => [Fatal error: Cannot use argument unpacking after named arguments @2|Stack trace:|#0 {main}] 255
f(...$c, 1, yield 2); => [Fatal error: Cannot use positional argument after argument unpacking @2|Stack trace:|#0 {main}] 255
f(yield 1, x: ...$a); => [Parse error: syntax error, unexpected token "..." @2] 255
function g() { f(a: 1, 2); } => [Fatal error: Cannot use positional argument after named argument @2|Stack trace:|#0 {main}] 255
function f(...$a) { var_dump(count($a)); } f(1, 2, x: 3); => [int(3)] 0
