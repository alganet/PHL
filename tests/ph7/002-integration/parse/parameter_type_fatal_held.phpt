--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parameter type php refuses compiling loses to a syntax error after it
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-param-type-held-' . getmypid();
@mkdir($dir);

$cases = [
    'function f ( never [ \S ] string $p ) {}',
    'function f ( never $p 1 ) {}',
    'function f ( object|A $p, $q $r ) {}',
    'function f ( ?null $p ) { 1 2 }',
    'function f ( never $p ) {}',
    'function f ( void|int $p ) {}',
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
function f ( never [ \S ] string $p ) {}
    Parse error: syntax error, unexpected token "[", expecting variable (line 2)
function f ( never $p 1 ) {}
    Parse error: syntax error, unexpected integer "1", expecting ")" (line 2)
function f ( object|A $p, $q $r ) {}
    Parse error: syntax error, unexpected variable "$r", expecting ")" (line 2)
function f ( ?null $p ) { 1 2 }
    Parse error: syntax error, unexpected integer "2" (line 2)
function f ( never $p ) {}
    Fatal error: never cannot be used as a parameter type (line 2)
function f ( void|int $p ) {}
    Fatal error: Void can only be used as a standalone type (line 2)
