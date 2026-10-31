--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
new with a bare namespace keyword opening an argument is a label wanting its colon
--FILE--
<?php
$cases = [
    'f(new namespace);',
    'f(1, new namespace);',
    'namespace Foo; var_dump(new namespace::$foo);',
    'new namespace;',
    '[new namespace];',
    'namespace Foo; class X {} var_dump(f(new namespace\X)); function f($x) { return $x; }',
];
$dir = sys_get_temp_dir() . '/phl-newns-' . getmypid();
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
f(new namespace); => [Parse error: syntax error, unexpected token "namespace", expecting ":" @2] 255
f(1, new namespace); => [Parse error: syntax error, unexpected token "namespace", expecting ":" @2] 255
namespace Foo; var_dump(new namespace::$foo); => [Parse error: syntax error, unexpected token "namespace", expecting ":" @2] 255
new namespace; => [Parse error: syntax error, unexpected token "namespace", expecting "class" @2] 255
[new namespace]; => [Parse error: syntax error, unexpected token "namespace", expecting "class" @2] 255
namespace Foo; class X {} var_dump(f(new namespace\X)); function f($x) { return $x; } => [object(Foo\X)#1 (0) {|}] 0
