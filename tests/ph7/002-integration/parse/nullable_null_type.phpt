--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
?null is refused with php's sentence
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-nullable-null-' . getmypid();
@mkdir($dir);

$cases = [
    'function f( ?null $b ) {}',
    'function f(): ?NULL {}',
    'class A { public ?null $p; }',
    'function f( null $b ) {}',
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
function f( ?null $b ) {}
    null cannot be marked as nullable (line 2)
function f(): ?NULL {}
    null cannot be marked as nullable (line 2)
class A { public ?null $p; }
    null cannot be marked as nullable (line 2)
function f( null $b ) {}
    accepted
