--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An override of a by-reference method must return by reference too
--FILE--
<?php
$cases = [
    'class B { function &t() {} } class S extends B { function t() {} } echo "not reached";',
    'interface I { function &t(); } class S implements I { function t() {} }',
    'abstract class A { abstract function &g(); } class C extends A { function g() {} }',
    'trait T { abstract function &t(); } class S { use T; function t() {} }',
    'class B { function t() {} } class S extends B { function &t() {} } echo "a by-reference override is fine\n";',
    'class B { private function &t() {} } class S extends B { function t() {} } echo "a private one is not inherited\n";',
];
$dir = sys_get_temp_dir() . '/phl-refretr-' . getmypid();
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
class B { function &t() {} } class S extends B { function t() {} } echo "not reached"; => [Fatal error: Declaration of S::t() must be compatible with & B::t() @2|Stack trace:|#0 {main}] 255
interface I { function &t(); } class S implements I { function t() {} } => [Fatal error: Declaration of S::t() must be compatible with & I::t() @2|Stack trace:|#0 {main}] 255
abstract class A { abstract function &g(); } class C extends A { function g() {} } => [Fatal error: Declaration of C::g() must be compatible with & A::g() @2|Stack trace:|#0 {main}] 255
trait T { abstract function &t(); } class S { use T; function t() {} } => [Fatal error: Declaration of S::t() must be compatible with & T::t() @2|Stack trace:|#0 {main}] 255
class B { function t() {} } class S extends B { function &t() {} } echo "a by-reference override is fine\n"; => [a by-reference override is fine] 0
class B { private function &t() {} } class S extends B { function t() {} } echo "a private one is not inherited\n"; => [a private one is not inherited] 0
