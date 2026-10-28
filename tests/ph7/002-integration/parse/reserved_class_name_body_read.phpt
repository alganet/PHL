--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class refused for a reserved name has its body read, and an error there is the answer
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-reserved-body-' . getmypid();
@mkdir($dir);

$cases = [
    'class int { public private $y; }',
    'class self { abstract final function f(); }',
    'interface self { function f() { 1 2; } }',
    'trait parent { public $x l; }',
    'class int { const int A = "x"; }',
    'class int {} echo 1;',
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
class int { public private $y; }
    Fatal error: Multiple access type modifiers are not allowed (line 2)
class self { abstract final function f(); }
    Fatal error: Cannot use the final modifier on an abstract method (line 2)
interface self { function f() { 1 2; } }
    Parse error: syntax error, unexpected integer "2" (line 2)
trait parent { public $x l; }
    Parse error: syntax error, unexpected identifier "l", expecting "," or ";" (line 2)
class int { const int A = "x"; }
    Fatal error: Cannot use "int" as a class name as it is reserved (line 2)
class int {} echo 1;
    Fatal error: Cannot use "int" as a class name as it is reserved (line 2)
