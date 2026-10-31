--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A fully qualified namespaced callee declared earlier is known while the call compiles
--FILE--
<?php
$cases = [
    'namespace N; function test($a) {} echo "not reached\n"; \N\test($arr[]);',
    'namespace N\M; function test($a) {} echo "not reached\n"; \n\m\TEST($arr[]);',
    'namespace N; function test(&$a) { $a = 1; } \N\test($arr[]); var_dump($arr);',
    'namespace N; function test($a, ...$r) {} echo "not reached\n"; \N\test(1, 2, $arr[]);',
    'namespace N; echo "runs\n"; \N\later($arr[]); function later($a) {}',
    'namespace N; if (1) { function test($a) {} } echo "runs\n"; \N\test($arr[]);',
];
$dir = sys_get_temp_dir() . '/phl-qualcallee-' . getmypid();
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
namespace N; function test($a) {} echo "not reached\n"; \N\test($arr[]); => [Fatal error: Cannot use [] for reading @2|Stack trace:|#0 {main}] 255
namespace N\M; function test($a) {} echo "not reached\n"; \n\m\TEST($arr[]); => [Fatal error: Cannot use [] for reading @2|Stack trace:|#0 {main}] 255
namespace N; function test(&$a) { $a = 1; } \N\test($arr[]); var_dump($arr); => [array(1) {|  [0]=>|  int(1)|}] 0
namespace N; function test($a, ...$r) {} echo "not reached\n"; \N\test(1, 2, $arr[]); => [Fatal error: Cannot use [] for reading @2|Stack trace:|#0 {main}] 255
namespace N; echo "runs\n"; \N\later($arr[]); function later($a) {} => [runs|Fatal error: Uncaught Error: Cannot use [] for reading @2|Stack trace:|#0 {main}|  thrown @2] 255
namespace N; if (1) { function test($a) {} } echo "runs\n"; \N\test($arr[]); => [runs|Fatal error: Uncaught Error: Cannot use [] for reading @2|Stack trace:|#0 {main}|  thrown @2] 255
