--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A specialized built-in's result cannot be passed or bound by reference
--FILE--
<?php
$cases = [
    'function f(&$r) {} try { f(strlen("d")); } catch (Error $e) { echo $e->getMessage(), "\n"; }',
    'function f(&$r) {} try { f(count([1])); } catch (Error $e) { echo $e->getMessage(), "\n"; }',
    'function f(&$r) {} try { f(strlen(...)); } catch (Error $e) { echo $e->getMessage(), "\n"; }',
    'try { str_replace("a", "b", "c", strlen("d")); } catch (Error $e) { echo $e->getMessage(), "\n"; }',
    'function f(&$r) {} f(strrev("d")); echo "an ordinary call is a notice\n";',
    'function f(&$r) {} f(strlen(...["d"])); echo "an unpacked call is not specialized\n";',
    '$r =& strlen("foo");',
    'function g() { $r = &count([1]); }',
    '$r =& strrev("foo"); echo "an ordinary call is a notice\n";',
];
$dir = sys_get_temp_dir() . '/phl-specref-' . getmypid();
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
function f(&$r) {} try { f(strlen("d")); } catch (Error $e) { echo $e->getMessage(), "\n"; } => [f(): Argument #1 ($r) could not be passed by reference] 0
function f(&$r) {} try { f(count([1])); } catch (Error $e) { echo $e->getMessage(), "\n"; } => [f(): Argument #1 ($r) could not be passed by reference] 0
function f(&$r) {} try { f(strlen(...)); } catch (Error $e) { echo $e->getMessage(), "\n"; } => [f(): Argument #1 ($r) could not be passed by reference] 0
try { str_replace("a", "b", "c", strlen("d")); } catch (Error $e) { echo $e->getMessage(), "\n"; } => [str_replace(): Argument #4 ($count) could not be passed by reference] 0
function f(&$r) {} f(strrev("d")); echo "an ordinary call is a notice\n"; => [Notice: Only variables should be passed by reference @2|an ordinary call is a notice] 0
function f(&$r) {} f(strlen(...["d"])); echo "an unpacked call is not specialized\n"; => [Notice: Only variables should be passed by reference @2|an unpacked call is not specialized] 0
$r =& strlen("foo"); => [Fatal error: Cannot use result of built-in function in write context @2|Stack trace:|#0 {main}] 255
function g() { $r = &count([1]); } => [Fatal error: Cannot use result of built-in function in write context @2|Stack trace:|#0 {main}] 255
$r =& strrev("foo"); echo "an ordinary call is a notice\n"; => [Notice: Only variables should be assigned by reference @2|an ordinary call is a notice] 0
