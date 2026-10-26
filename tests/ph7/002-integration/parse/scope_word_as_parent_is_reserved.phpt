--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A bare self, parent or static is no parent, interface or trait name
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-scope-parent-' . getmypid();
@mkdir($dir);

$cases = [
    'class A extends self {}',
    'class A implements I, parent {}',
    'interface I extends Static {}',
    'enum E implements self {}',
    'class A { use parent; }',
    'trait T { use static; }',
    'class A extends self\\B {}',
    'class A extends self { function f( }',
    'class A { use \\self; function f( }',
    'class A implements \\parent { 1 }',
];

$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    $out = [];
    $rc = 0;
    exec(escapeshellarg(PHP_BINARY) . ' -l ' . escapeshellarg($file) . ' 2>&1', $out, $rc);
    $verdict = 'accepted';
    if (preg_match('/(?:Fatal|Parse) error: +(.*) in .* on line (\d+)/', implode("\n", $out), $m)) {
        $verdict = $m[1] . ' (line ' . $m[2] . ')';
    }
    echo $src, "\n    ", $verdict, "\n";
    @unlink($file);
}
@rmdir($dir);
--EXPECT--
class A extends self {}
    Cannot use "self" as class name, as it is reserved (line 2)
class A implements I, parent {}
    Cannot use "parent" as interface name, as it is reserved (line 2)
interface I extends Static {}
    Cannot use "static" as interface name, as it is reserved (line 2)
enum E implements self {}
    Cannot use "self" as interface name, as it is reserved (line 2)
class A { use parent; }
    Cannot use "parent" as trait name, as it is reserved (line 2)
trait T { use static; }
    Cannot use "static" as trait name, as it is reserved (line 2)
class A extends self\B {}
    accepted
class A extends self { function f( }
    Unclosed '(' does not match '}' (line 2)
class A { use \self; function f( }
    Unclosed '(' does not match '}' (line 2)
class A implements \parent { 1 }
    syntax error, unexpected integer "1", expecting "function" (line 2)
