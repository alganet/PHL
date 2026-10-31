--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A non-array spread is a compile fatal only in a literal that folds whole
--FILE--
<?php
$cases = [
    'if (0) { $a = [...1, $b]; } echo "not folded: compiles\n";',
    'try { $b = []; $a = [$b, ...1]; } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }',
    'if (0) { $a = ["k" => $v, ...null]; } echo "not folded: compiles\n";',
    'if (0) { $a = [1, ...2]; }',
    'if (0) { $a = [..."a" . "b", 2]; }',
    'if (0) { $a = [[...M_PI], 3]; }',
    'var_dump([...[1, 2], ...[3]]);',
];
$dir = sys_get_temp_dir() . '/phl-spreadfold-' . getmypid();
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
if (0) { $a = [...1, $b]; } echo "not folded: compiles\n"; => [not folded: compiles] 0
try { $b = []; $a = [$b, ...1]; } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } => [Error: Only arrays and Traversables can be unpacked, int given] 0
if (0) { $a = ["k" => $v, ...null]; } echo "not folded: compiles\n"; => [not folded: compiles] 0
if (0) { $a = [1, ...2]; } => [Fatal error: Only arrays and Traversables can be unpacked, int given @2|Stack trace:|#0 {main}] 255
if (0) { $a = [..."a" . "b", 2]; } => [Fatal error: Only arrays and Traversables can be unpacked, string given @2|Stack trace:|#0 {main}] 255
if (0) { $a = [[...M_PI], 3]; } => [Fatal error: Only arrays and Traversables can be unpacked, float given @2|Stack trace:|#0 {main}] 255
var_dump([...[1, 2], ...[3]]); => [array(3) {|  [0]=>|  int(1)|  [1]=>|  int(2)|  [2]=>|  int(3)|}] 0
