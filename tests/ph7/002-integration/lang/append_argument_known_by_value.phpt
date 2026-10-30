--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An append passed to a known by-value parameter is php's compile fatal
--FILE--
<?php
$cases = [
    'function test($v) {} test($arr[]);',
    'function test($v) {} test($o->p[]);',
    'function test($v) {} test($arr[][0]);',
    'function test($a, ...$v) {} test(1, 2, $arr[]);',
    'function test() {} test($arr[]);',
    'strlen($arr[]);',
    'echo "ran\n"; \\STRLEN($arr[]);',
    'function test($v) {} test($arr[]); $x = ;',
    'function test(&$v) {} test($arr[]); echo count($arr), "\n";',
    'sscanf("1 2", "%d %d", $a[], $a[]); echo count($a), "\n";',
    'try { test($arr[]); } catch (Error $e) { echo $e->getMessage(), "\n"; } function test($v) {}',
    'if (1) { function test($v) {} } try { test($arr[]); } catch (Error $e) { echo $e->getMessage(), "\n"; }',
    'namespace N; try { strlen($arr[]); } catch (\\Error $e) { echo $e->getMessage(), "\n"; }',
];
$dir = sys_get_temp_dir() . '/phl-appcomp-' . getmypid();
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
function test($v) {} test($arr[]); => [Fatal error: Cannot use [] for reading @2|Stack trace:|#0 {main}] 255
function test($v) {} test($o->p[]); => [Fatal error: Cannot use [] for reading @2|Stack trace:|#0 {main}] 255
function test($v) {} test($arr[][0]); => [Fatal error: Cannot use [] for reading @2|Stack trace:|#0 {main}] 255
function test($a, ...$v) {} test(1, 2, $arr[]); => [Fatal error: Cannot use [] for reading @2|Stack trace:|#0 {main}] 255
function test() {} test($arr[]); => [Fatal error: Cannot use [] for reading @2|Stack trace:|#0 {main}] 255
strlen($arr[]); => [Fatal error: Cannot use [] for reading @2|Stack trace:|#0 {main}] 255
echo "ran\n"; \STRLEN($arr[]); => [Fatal error: Cannot use [] for reading @2|Stack trace:|#0 {main}] 255
function test($v) {} test($arr[]); $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
function test(&$v) {} test($arr[]); echo count($arr), "\n"; => [1] 0
sscanf("1 2", "%d %d", $a[], $a[]); echo count($a), "\n"; => [2] 0
try { test($arr[]); } catch (Error $e) { echo $e->getMessage(), "\n"; } function test($v) {} => [Cannot use [] for reading] 0
if (1) { function test($v) {} } try { test($arr[]); } catch (Error $e) { echo $e->getMessage(), "\n"; } => [Cannot use [] for reading] 0
namespace N; try { strlen($arr[]); } catch (\Error $e) { echo $e->getMessage(), "\n"; } => [Cannot use [] for reading] 0
