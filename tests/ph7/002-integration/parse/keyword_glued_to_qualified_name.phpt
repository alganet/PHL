--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word glued to a backslash name is part of the name
--FILE--
<?php
$cases = [
    'interface A {} class B implements\\A {}',
    'class A {} class B extends\\A {}',
    '$x = 1 instanceof\\A;',
    'echo\\strlen("a");',
    'class A {} $x = new\\A;',
    'namespace X; class Y {} function f() { return 1; } echo namespace\\Y::class, \\X\\f(), \\strlen("ab"), "\n";',
];
$dir = sys_get_temp_dir() . '/phl-glued-' . getmypid();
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
interface A {} class B implements\A {} => [Parse error: syntax error, unexpected namespaced name "implements\A", expecting "{" @2] 255
class A {} class B extends\A {} => [Parse error: syntax error, unexpected namespaced name "extends\A", expecting "{" @2] 255
$x = 1 instanceof\A; => [Parse error: syntax error, unexpected namespaced name "instanceof\A" @2] 255
echo\strlen("a"); => [Fatal error: Uncaught Error: Call to undefined function echo\strlen() @2|Stack trace:|#0 {main}|  thrown @2] 255
class A {} $x = new\A; => [Fatal error: Uncaught Error: Undefined constant "new\A" @2|Stack trace:|#0 {main}|  thrown @2] 255
namespace X; class Y {} function f() { return 1; } echo namespace\Y::class, \X\f(), \strlen("ab"), "\n"; => [X\Y12] 0
