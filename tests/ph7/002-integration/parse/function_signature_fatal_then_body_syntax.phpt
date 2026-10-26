--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A function signature php refuses after parsing loses to a syntax error in its body
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-sig-fatal-' . getmypid();
@mkdir($dir);

$cases = [
    'function __construct( public int $x ) { public }',
    'function f( public int $x ) { 1 1; }',
    'function f( public int $x ) {}',
    'function f( self $x ) { 1 1; }',
    '$f = function ( int $a, int $a ) { 1 1; };',
    'function f(): static { 1 1; }',
    'function f(): \\int { 1 1; }',
    'function f(): static ;',
    'function f(): static {}',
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
function __construct( public int $x ) { public }
    syntax error, unexpected token "public" (line 2)
function f( public int $x ) { 1 1; }
    syntax error, unexpected integer "1" (line 2)
function f( public int $x ) {}
    Cannot declare promoted property outside a constructor (line 2)
function f( self $x ) { 1 1; }
    syntax error, unexpected integer "1" (line 2)
$f = function ( int $a, int $a ) { 1 1; };
    syntax error, unexpected integer "1" (line 2)
function f(): static { 1 1; }
    syntax error, unexpected integer "1" (line 2)
function f(): \int { 1 1; }
    syntax error, unexpected integer "1" (line 2)
function f(): static ;
    syntax error, unexpected token ";", expecting "{" (line 2)
function f(): static {}
    Cannot use "static" when no class scope is active (line 2)
