--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait alias's static, abstract or readonly modifier is refused compiling
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-trait-alias-mod-' . getmypid();
@mkdir($dir);

$cases = [
    'class A { use T { f as static g; } }',
    'class A { use T { f as abstract g; } }',
    'class A { use T { f as readonly g; } }',
    'class A { use T { f as static; } }',
    'class A { use T { f as static g; } } 1 2;',
    'trait T { function f() {} } class A { use T { f as final g; } }',
];

$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    $out = [];
    $rc = 0;
    exec(escapeshellarg(PHP_BINARY) . ' -l ' . escapeshellarg($file) . ' 2>&1', $out, $rc);
    $verdict = 'accepted';
    if (preg_match('/(Fatal error|Parse error): +(.*) in \S+ on line (\d+)/', implode("\n", $out), $m)) {
        $verdict = $m[1] . ': ' . $m[2] . ' (line ' . $m[3] . ')';
    }
    echo $src, "\n    ", $verdict, "\n";
    @unlink($file);
}
@rmdir($dir);
--EXPECT--
class A { use T { f as static g; } }
    Fatal error: Cannot use "static" as method modifier in trait alias (line 2)
class A { use T { f as abstract g; } }
    Fatal error: Cannot use "abstract" as method modifier in trait alias (line 2)
class A { use T { f as readonly g; } }
    Fatal error: Cannot use the readonly modifier on a method (line 2)
class A { use T { f as static; } }
    Fatal error: Cannot use "static" as method modifier in trait alias (line 2)
class A { use T { f as static g; } } 1 2;
    Parse error: syntax error, unexpected integer "2" (line 2)
trait T { function f() {} } class A { use T { f as final g; } }
    accepted
