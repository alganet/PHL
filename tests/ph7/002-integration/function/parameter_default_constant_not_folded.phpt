--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parameter default folds no named constant
--FILE--
<?php
$cases = [
    'echo "compiled\n"; function f($a = [...PHP_EOL]) {} try { f(); } catch (Error $e) { echo $e->getMessage(), "\n"; }',
    'echo "compiled\n"; class A { function m($a = [...M_PI]) {} }',
    'echo "compiled\n"; function f($a = [...true]) {}',
    'echo "compiled\n"; function f($a = [...1]) {}',
    'echo "compiled\n"; const C = [...PHP_EOL];',
    'echo "compiled\n"; class A { const C = [...PHP_EOL]; }',
    'function f($a = PHP_EOL . "x") { return $a; } var_dump(f() === PHP_EOL . "x"); var_dump((new ReflectionParameter("f", 0))->getDefaultValueConstantName());',
];
$dir = sys_get_temp_dir() . '/phl-nosubst-' . getmypid();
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
echo "compiled\n"; function f($a = [...PHP_EOL]) {} try { f(); } catch (Error $e) { echo $e->getMessage(), "\n"; } => [compiled|Only arrays can be unpacked in constant expression] 0
echo "compiled\n"; class A { function m($a = [...M_PI]) {} } => [compiled] 0
echo "compiled\n"; function f($a = [...true]) {} => [Fatal error: Only arrays and Traversables can be unpacked, true given @2|Stack trace:|#0 {main}] 255
echo "compiled\n"; function f($a = [...1]) {} => [Fatal error: Only arrays and Traversables can be unpacked, int given @2|Stack trace:|#0 {main}] 255
echo "compiled\n"; const C = [...PHP_EOL]; => [Fatal error: Only arrays and Traversables can be unpacked, string given @2|Stack trace:|#0 {main}] 255
echo "compiled\n"; class A { const C = [...PHP_EOL]; } => [Fatal error: Only arrays and Traversables can be unpacked, string given @2|Stack trace:|#0 {main}] 255
function f($a = PHP_EOL . "x") { return $a; } var_dump(f() === PHP_EOL . "x"); var_dump((new ReflectionParameter("f", 0))->getDefaultValueConstantName()); => [bool(true)|NULL] 0
