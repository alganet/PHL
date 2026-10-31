--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The enum keyword before a name is no type
--FILE--
<?php
$cases = [
    'class A { public enum int $p = 1; }',
    'class A { public enum function f() {} }',
    'function f(enum int $a) {}',
    'function f(): enum int {}',
    'function f(int ...$a): ?enum int {}',
    '$f = function ($a) use ($b): enum int { return 1; };',
    'try {} catch (E | enum F $e) {}',
    'class enum extends Exception {} function f(enum $e): enum { return $e; } try { throw f(new enum); } catch (enum $e) { echo get_class($e), "\n"; }',
];
$dir = sys_get_temp_dir() . '/phl-enumtype-' . getmypid();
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
class A { public enum int $p = 1; } => [Parse error: syntax error, unexpected token "enum", expecting variable @2] 255
class A { public enum function f() {} } => [Parse error: syntax error, unexpected token "enum", expecting variable @2] 255
function f(enum int $a) {} => [Parse error: syntax error, unexpected token "enum", expecting variable @2] 255
function f(): enum int {} => [Parse error: syntax error, unexpected token "enum" @2] 255
function f(int ...$a): ?enum int {} => [Parse error: syntax error, unexpected token "enum" @2] 255
$f = function ($a) use ($b): enum int { return 1; }; => [Parse error: syntax error, unexpected token "enum" @2] 255
try {} catch (E | enum F $e) {} => [Parse error: syntax error, unexpected token "enum" @2] 255
class enum extends Exception {} function f(enum $e): enum { return $e; } try { throw f(new enum); } catch (enum $e) { echo get_class($e), "\n"; } => [enum] 0
