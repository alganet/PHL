--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A named argument to a known callee is judged against the parameter it names
--FILE--
<?php
$cases = [
    'function f(&$r) {} echo "not reached\n"; f(r: [0][0]);',
    'function f($a, &$r) {} echo "not reached\n"; f(r: [0][0], a: 1);',
    'function f($v) {} echo "not reached\n"; f(v: $a[]);',
    'class C { static function m(&$r) {} } echo "not reached\n"; C::m(r: [0][0]);',
    'echo "not reached\n"; preg_match(pattern: "/a/", subject: "a", matches: [0][0]);',
    'echo "not reached\n"; strlen(string: $a[]);',
    'function f(&...$r) {} echo "runs\n"; try { f(x: [0][0]); } catch (Error $e) { echo $e->getMessage(), "\n"; }',
    'function f($r) { return $r; } echo f(r: [9][0]), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-namedknown-' . getmypid();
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
function f(&$r) {} echo "not reached\n"; f(r: [0][0]); => [Fatal error: Cannot use temporary expression in write context @2|Stack trace:|#0 {main}] 255
function f($a, &$r) {} echo "not reached\n"; f(r: [0][0], a: 1); => [Fatal error: Cannot use temporary expression in write context @2|Stack trace:|#0 {main}] 255
function f($v) {} echo "not reached\n"; f(v: $a[]); => [Fatal error: Cannot use [] for reading @2|Stack trace:|#0 {main}] 255
class C { static function m(&$r) {} } echo "not reached\n"; C::m(r: [0][0]); => [Fatal error: Cannot use temporary expression in write context @2|Stack trace:|#0 {main}] 255
echo "not reached\n"; preg_match(pattern: "/a/", subject: "a", matches: [0][0]); => [Fatal error: Cannot use temporary expression in write context @2|Stack trace:|#0 {main}] 255
echo "not reached\n"; strlen(string: $a[]); => [Fatal error: Cannot use [] for reading @2|Stack trace:|#0 {main}] 255
function f(&...$r) {} echo "runs\n"; try { f(x: [0][0]); } catch (Error $e) { echo $e->getMessage(), "\n"; } => [runs|Cannot use temporary expression in write context] 0
function f($r) { return $r; } echo f(r: [9][0]), "\n"; => [9] 0
