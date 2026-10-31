--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A static method of a class bound while the file compiles is known to the call naming it
--FILE--
<?php
$cases = [
    'class C { static function m(&$r) {} } echo "not reached\n"; C::m([0][0]);',
    'class P { static function m(&$r) {} } class C extends P {} echo "not reached\n"; C::m([0][0]);',
    'class C { static function m(&$r) {} function f() { echo "not reached\n"; self::m([0][0]); } }',
    'class C { static function m($r) {} } echo "not reached\n"; C::m($a[]);',
    'namespace N; class C { static function m(&$r) {} } echo "not reached\n"; C::m([0][0]);',
    'interface I {} class C implements I { static function m(&$r) {} } echo "runs\n"; try { C::m([0][0]); } catch (Error $e) { echo $e->getMessage(), "\n"; }',
    'echo "runs\n"; try { C::m([0][0]); } catch (Error $e) { echo $e->getMessage(), "\n"; } class C { static function m(&$r) {} }',
    'if (1) { class C { static function m(&$r) {} } } echo "runs\n"; try { C::m([0][0]); } catch (Error $e) { echo $e->getMessage(), "\n"; }',
    'class C { function f() { echo "runs\n"; try { self::m([0][0]); } catch (Error $e) { echo $e->getMessage(), "\n"; } } static function m(&$r) {} } (new C)->f();',
    'class C { static function m($r) { return $r; } } echo C::m([7][0]), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-staticknown-' . getmypid();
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
class C { static function m(&$r) {} } echo "not reached\n"; C::m([0][0]); => [Fatal error: Cannot use temporary expression in write context @2|Stack trace:|#0 {main}] 255
class P { static function m(&$r) {} } class C extends P {} echo "not reached\n"; C::m([0][0]); => [Fatal error: Cannot use temporary expression in write context @2|Stack trace:|#0 {main}] 255
class C { static function m(&$r) {} function f() { echo "not reached\n"; self::m([0][0]); } } => [Fatal error: Cannot use temporary expression in write context @2|Stack trace:|#0 {main}] 255
class C { static function m($r) {} } echo "not reached\n"; C::m($a[]); => [Fatal error: Cannot use [] for reading @2|Stack trace:|#0 {main}] 255
namespace N; class C { static function m(&$r) {} } echo "not reached\n"; C::m([0][0]); => [Fatal error: Cannot use temporary expression in write context @2|Stack trace:|#0 {main}] 255
interface I {} class C implements I { static function m(&$r) {} } echo "runs\n"; try { C::m([0][0]); } catch (Error $e) { echo $e->getMessage(), "\n"; } => [runs|Cannot use temporary expression in write context] 0
echo "runs\n"; try { C::m([0][0]); } catch (Error $e) { echo $e->getMessage(), "\n"; } class C { static function m(&$r) {} } => [runs|Cannot use temporary expression in write context] 0
if (1) { class C { static function m(&$r) {} } } echo "runs\n"; try { C::m([0][0]); } catch (Error $e) { echo $e->getMessage(), "\n"; } => [runs|Cannot use temporary expression in write context] 0
class C { function f() { echo "runs\n"; try { self::m([0][0]); } catch (Error $e) { echo $e->getMessage(), "\n"; } } static function m(&$r) {} } (new C)->f(); => [runs|Cannot use temporary expression in write context] 0
class C { static function m($r) { return $r; } } echo C::m([7][0]), "\n"; => [7] 0
