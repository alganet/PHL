--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
iterable in an intersection type is refused under its expansion Traversable|array
--FILE--
<?php
$cases = [
    'interface X {} function f(): iterable&X {}',
    'interface X {} function f(X&ITERABLE $a) {}',
    'interface X {} function f(): (X&iterable)|int {}',
    'interface X {} class C { public X&iterable $p; }',
];
$dir = sys_get_temp_dir() . '/phl-iter-inter-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/ in \S+:(\d+)$/'], [' @$1', ' @$1'], $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
interface X {} function f(): iterable&X {} => [Fatal error: Type Traversable|array cannot be part of an intersection type @2|Stack trace:|#0 {main}] 255
interface X {} function f(X&ITERABLE $a) {} => [Fatal error: Type Traversable|array cannot be part of an intersection type @2|Stack trace:|#0 {main}] 255
interface X {} function f(): (X&iterable)|int {} => [Fatal error: Type Traversable|array cannot be part of an intersection type @2|Stack trace:|#0 {main}] 255
interface X {} class C { public X&iterable $p; } => [Fatal error: Type Traversable|array cannot be part of an intersection type @2|Stack trace:|#0 {main}] 255
