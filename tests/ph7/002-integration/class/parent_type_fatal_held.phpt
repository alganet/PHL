--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parent type with no parent class is a fatal a later syntax error in the signature beats
--FILE--
<?php
$cases = [
    'class A { function f(): parent {} }',
    'class A { function f(parent $p) {} }',
    'interface I { public function f(): parent void; }',
    'class A { const parent int X = 1; }',
    'class A { function f(): parent $x {} }',
    'class A { function f(parent $p, int $q = ) {} }',
    'class A { function f(): parent {} function g() { $x = ; } }',
    'class B {} class A extends B { function f(): parent { return new B; } } echo get_class((new A)->f()), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-parentheld-' . getmypid();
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
class A { function f(): parent {} } => [Fatal error: Cannot use "parent" when current class scope has no parent @2|Stack trace:|#0 {main}] 255
class A { function f(parent $p) {} } => [Fatal error: Cannot use "parent" when current class scope has no parent @2|Stack trace:|#0 {main}] 255
interface I { public function f(): parent void; } => [Parse error: syntax error, unexpected identifier "void", expecting ";" or "{" @2] 255
class A { const parent int X = 1; } => [Parse error: syntax error, unexpected identifier "X", expecting "=" @2] 255
class A { function f(): parent $x {} } => [Parse error: syntax error, unexpected variable "$x", expecting ";" or "{" @2] 255
class A { function f(parent $p, int $q = ) {} } => [Parse error: syntax error, unexpected token ")" @2] 255
class A { function f(): parent {} function g() { $x = ; } } => [Parse error: syntax error, unexpected token ";" @2] 255
class B {} class A extends B { function f(): parent { return new B; } } echo get_class((new A)->f()), "\n"; => [B] 0
