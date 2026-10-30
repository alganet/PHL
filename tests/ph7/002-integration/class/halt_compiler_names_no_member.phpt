--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
__halt_compiler names no class constant, case, method, adaptation or :: member
--FILE--
<?php
class P { public $__halt_compiler = 2; }
$o = new P;
echo $o->__halt_compiler, " ", $o?->__halt_compiler, "\n";
$cases = [
    'class C { const __halt_compiler = 1; }',
    'interface I { const __HALT_COMPILER = 1; }',
    'enum E { case __halt_compiler; }',
    'trait T { function __halt_compiler() {} }',
    'echo C::__halt_compiler();',
    '$x = C::__halt_compiler;',
    'class C { use T { x as __halt_compiler; } }',
    'class C { use T { x as protected __halt_compiler; } }',
    'class C { use T { T::__halt_compiler insteadof U; } }',
];
$dir = sys_get_temp_dir() . '/phl-haltcompname-' . getmypid();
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
2 2
class C { const __halt_compiler = 1; } => [Parse error: syntax error, unexpected token "__halt_compiler" @2] 255
interface I { const __HALT_COMPILER = 1; } => [Parse error: syntax error, unexpected token "__halt_compiler" @2] 255
enum E { case __halt_compiler; } => [Parse error: syntax error, unexpected token "__halt_compiler" @2] 255
trait T { function __halt_compiler() {} } => [Parse error: syntax error, unexpected token "__halt_compiler" @2] 255
echo C::__halt_compiler(); => [Parse error: syntax error, unexpected token "__halt_compiler" @2] 255
$x = C::__halt_compiler; => [Parse error: syntax error, unexpected token "__halt_compiler" @2] 255
class C { use T { x as __halt_compiler; } } => [Parse error: syntax error, unexpected token "__halt_compiler" @2] 255
class C { use T { x as protected __halt_compiler; } } => [Parse error: syntax error, unexpected token "__halt_compiler", expecting ";" @2] 255
class C { use T { T::__halt_compiler insteadof U; } } => [Parse error: syntax error, unexpected token "__halt_compiler" @2] 255
