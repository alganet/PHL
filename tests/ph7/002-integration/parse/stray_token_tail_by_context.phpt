--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray token's "expecting" tail is the closer of the construct it stands in
--DESCRIPTION--
php names what its parser still wanted after the expression a stray token
interrupts: none inside a grouping paren or a match subject, "}" after a
match arm's result and "=>" after its condition, "," or ";" in a class
constant or property default, ";" in an enum case value, ")" in a parameter
default. Here every one of these took the enclosing statement's closer, or
none at all.
Each snippet is linted in a process of its own through PHP_BINARY.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-stray-tail-' . getmypid();
@mkdir($dir);

$cases = [
    'echo (1 2);',
    'return (1 + 2 3);',
    'echo $a[(1 2)];',
    'for ((1 2);;) {}',
    'echo match (1 2) {};',
    'match (1) { 1 => 1 2 };',
    'match (1) { 1 => 1 2, 3 => 4 };',
    'match (1) { 1, 2 3 => 4 };',
    'match (1) { default => 1 2 };',
    'echo match (1) { 1 => 2 } 3;',
    'class C { const A = 1, B = 2 3; }',
    'class C { public $p = 1 2, $q; }',
    'class C { public static $s = 1 2; }',
    'enum E: int { case A = 1 2; }',
    'function f($a = 1 2, $b) {}',
    'fn ($a = 1 2) => 1;',
    'class C { function __construct(public $a = 1 2) {} }',
    'function f($a = (1 2)) {}',
];

$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    $out = [];
    $rc = 0;
    exec(escapeshellarg(PHP_BINARY) . ' -l ' . escapeshellarg($file) . ' 2>&1', $out, $rc);
    $verdict = 'accepted';
    if (preg_match('/syntax error, (.*) in .* on line (\d+)/', implode("\n", $out), $m)) {
        $verdict = $m[1];
    } elseif ($rc !== 0) {
        $verdict = 'REFUSED: ' . implode(' | ', $out);
    }
    echo $src, "\n    ", $verdict, "\n";
    @unlink($file);
}
@rmdir($dir);
--EXPECT--
echo (1 2);
    unexpected integer "2"
return (1 + 2 3);
    unexpected integer "3"
echo $a[(1 2)];
    unexpected integer "2"
for ((1 2);;) {}
    unexpected integer "2"
echo match (1 2) {};
    unexpected integer "2"
match (1) { 1 => 1 2 };
    unexpected integer "2", expecting "}"
match (1) { 1 => 1 2, 3 => 4 };
    unexpected integer "2", expecting "}"
match (1) { 1, 2 3 => 4 };
    unexpected integer "3", expecting "=>"
match (1) { default => 1 2 };
    unexpected integer "2", expecting "}"
echo match (1) { 1 => 2 } 3;
    unexpected integer "3", expecting "," or ";"
class C { const A = 1, B = 2 3; }
    unexpected integer "3", expecting "," or ";"
class C { public $p = 1 2, $q; }
    unexpected integer "2", expecting "," or ";"
class C { public static $s = 1 2; }
    unexpected integer "2", expecting "," or ";"
enum E: int { case A = 1 2; }
    unexpected integer "2", expecting ";"
function f($a = 1 2, $b) {}
    unexpected integer "2", expecting ")"
fn ($a = 1 2) => 1;
    unexpected integer "2", expecting ")"
class C { function __construct(public $a = 1 2) {} }
    unexpected integer "2", expecting ")"
function f($a = (1 2)) {}
    unexpected integer "2"
