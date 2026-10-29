--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference generator's yield from is refused before its operand is compiled
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-byref-yf-order-' . getmypid();
@mkdir($dir);

$cases = [
    'function & g ( ) { yield from [ , 3 ] ; }',
    'function & g ( ) { yield from 1 2; }',
    'function g ( ) { yield from [ , 3 ] ; }',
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
function & g ( ) { yield from [ , 3 ] ; }
    Fatal error: Cannot use "yield from" inside a by-reference generator (line 2)
function & g ( ) { yield from 1 2; }
    Parse error: syntax error, unexpected integer "2" (line 2)
function g ( ) { yield from [ , 3 ] ; }
    Fatal error: Cannot use empty array elements in arrays (line 2)
