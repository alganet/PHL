--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A fully qualified self, parent or static names no class
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-fq-scope-' . getmypid();
@mkdir($dir);

$cases = [
    'new \self;',
    '$x = 1; $x instanceof \parent;',
    'echo \static::X;',
    '\Self::f();',
    'function f($x = new \self) {}',
    'try {} catch (A | \parent $e) {}',
    'class A extends \self {}',
    'class A implements I, \parent {}',
    'interface I extends \self {}',
    'class A { use \self; }',
    '#[\self] function g() {}',
    '#[A, \parent] class C {}',
    'echo \self::class;',
    'echo \self;',
    'new \self\A;',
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
new \self;
    '\self' is an invalid class name (line 2)
$x = 1; $x instanceof \parent;
    '\parent' is an invalid class name (line 2)
echo \static::X;
    '\static' is an invalid class name (line 2)
\Self::f();
    '\Self' is an invalid class name (line 2)
function f($x = new \self) {}
    '\self' is an invalid class name (line 2)
try {} catch (A | \parent $e) {}
    '\parent' is an invalid class name (line 2)
class A extends \self {}
    '\self' is an invalid class name (line 2)
class A implements I, \parent {}
    '\parent' is an invalid class name (line 2)
interface I extends \self {}
    '\self' is an invalid class name (line 2)
class A { use \self; }
    '\self' is an invalid class name (line 2)
#[\self] function g() {}
    '\self' is an invalid class name (line 2)
#[A, \parent] class C {}
    '\parent' is an invalid class name (line 2)
echo \self::class;
    accepted
echo \self;
    accepted
new \self\A;
    accepted
