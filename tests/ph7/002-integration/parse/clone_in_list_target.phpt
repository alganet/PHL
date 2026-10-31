--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A clone as a list() target is a function return value in write context
--FILE--
<?php
$cases = [
    'list(clone $a) = [1];',
    '[$x, [clone $a]] = [1, [2]];',
    'list("k" => clone $a) = [];',
    '[clone($a)] = [1];',
    '[(clone $a)->p] = [1];',
];
$dir = sys_get_temp_dir() . '/phl-clonelist-' . getmypid();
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
list(clone $a) = [1]; => [Fatal error: Can't use function return value in write context @2|Stack trace:|#0 {main}] 255
[$x, [clone $a]] = [1, [2]]; => [Fatal error: Can't use function return value in write context @2|Stack trace:|#0 {main}] 255
list("k" => clone $a) = []; => [Fatal error: Can't use function return value in write context @2|Stack trace:|#0 {main}] 255
[clone($a)] = [1]; => [Fatal error: Can't use function return value in write context @2|Stack trace:|#0 {main}] 255
[(clone $a)->p] = [1]; => [Fatal error: Cannot use result of built-in function in write context @2|Stack trace:|#0 {main}] 255
