--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parameter default that is no constant expression is refused only once the list parsed
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-param-default-held-' . getmypid();
@mkdir($dir);

$cases = [
    'function f ( int $a = $b , ? string 1 = null ) {}',
    '$f = function ( $a = $b , 1 ) {};',
    'class A { function m ( $a = $b , 1 ) {} }',
    'function f ( $a = $b , $c = $d ) {}',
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
function f ( int $a = $b , ? string 1 = null ) {}
    syntax error, unexpected integer "1", expecting variable (line 2)
$f = function ( $a = $b , 1 ) {};
    syntax error, unexpected integer "1", expecting variable (line 2)
class A { function m ( $a = $b , 1 ) {} }
    syntax error, unexpected integer "1", expecting variable (line 2)
function f ( $a = $b , $c = $d ) {}
    Constant expression contains invalid operations (line 2)
