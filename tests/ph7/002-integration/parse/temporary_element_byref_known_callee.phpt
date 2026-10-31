--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An element of a temporary passed by reference to a callee known at compile time is a compile error
--FILE--
<?php
$cases = [
    'function f(&$r) {} echo "not reached\n"; f([0][0]);',
    'echo "not reached\n"; sort([3, 1][0]);',
    'function f(&$r) {} echo "not reached\n"; f("abc"[0]);',
    'const K = [1]; function f(&$r) {} echo "not reached\n"; f(K[0]);',
    'function f($v, &$r) {} echo "not reached\n"; f(1, [0][0]);',
    'function f(&...$r) {} echo "not reached\n"; f(1, [0][0]);',
    'namespace N; function f(&$r) {} echo "not reached\n"; \N\f([0][0]);',
    'echo "not reached\n"; preg_match("/a/", "a", [0][0]);',
    'echo "runs\n"; $f = function (&$r) {}; try { $f([0][0]); } catch (Error $e) { echo $e->getMessage(), "\n"; }',
    'namespace N; function f(&$r) {} echo "runs\n"; try { f([0][0]); } catch (\Error $e) { echo $e->getMessage(), "\n"; }',
    'echo "runs\n"; try { f([0][0]); } catch (Error $e) { echo $e->getMessage(), "\n"; } function f(&$r) {}',
    'function f($r) { return $r; } echo f([5][0]), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-tempdimknown-' . getmypid();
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
function f(&$r) {} echo "not reached\n"; f([0][0]); => [Fatal error: Cannot use temporary expression in write context @2|Stack trace:|#0 {main}] 255
echo "not reached\n"; sort([3, 1][0]); => [Fatal error: Cannot use temporary expression in write context @2|Stack trace:|#0 {main}] 255
function f(&$r) {} echo "not reached\n"; f("abc"[0]); => [Fatal error: Cannot use temporary expression in write context @2|Stack trace:|#0 {main}] 255
const K = [1]; function f(&$r) {} echo "not reached\n"; f(K[0]); => [Fatal error: Cannot use temporary expression in write context @2|Stack trace:|#0 {main}] 255
function f($v, &$r) {} echo "not reached\n"; f(1, [0][0]); => [Fatal error: Cannot use temporary expression in write context @2|Stack trace:|#0 {main}] 255
function f(&...$r) {} echo "not reached\n"; f(1, [0][0]); => [Fatal error: Cannot use temporary expression in write context @2|Stack trace:|#0 {main}] 255
namespace N; function f(&$r) {} echo "not reached\n"; \N\f([0][0]); => [Fatal error: Cannot use temporary expression in write context @2|Stack trace:|#0 {main}] 255
echo "not reached\n"; preg_match("/a/", "a", [0][0]); => [Fatal error: Cannot use temporary expression in write context @2|Stack trace:|#0 {main}] 255
echo "runs\n"; $f = function (&$r) {}; try { $f([0][0]); } catch (Error $e) { echo $e->getMessage(), "\n"; } => [runs|Cannot use temporary expression in write context] 0
namespace N; function f(&$r) {} echo "runs\n"; try { f([0][0]); } catch (\Error $e) { echo $e->getMessage(), "\n"; } => [runs|Cannot use temporary expression in write context] 0
echo "runs\n"; try { f([0][0]); } catch (Error $e) { echo $e->getMessage(), "\n"; } function f(&$r) {} => [runs|Cannot use temporary expression in write context] 0
function f($r) { return $r; } echo f([5][0]), "\n"; => [5] 0
