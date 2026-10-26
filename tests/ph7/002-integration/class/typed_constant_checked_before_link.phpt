--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A typed class constant's literal value is judged before the class links
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-typed-const-' . getmypid();
@mkdir($dir);

$cases = [
    'class A extends Missing { public const X X = 1; }',
    'class A extends Missing { const int X = "a", Y = 2; }',
    'class A { const int|string X = 1.0; }',
    'class A { const float X = 1; const ?int Y = null; }',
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
class A extends Missing { public const X X = 1; }
    Cannot use int as value for class constant A::X of type X (line 2)
class A extends Missing { const int X = "a", Y = 2; }
    Cannot use string as value for class constant A::X of type int (line 2)
class A { const int|string X = 1.0; }
    Cannot use float as value for class constant A::X of type string|int (line 2)
class A { const float X = 1; const ?int Y = null; }
    accepted
