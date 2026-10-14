--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An array literal left open names php's token: the statement end expecting "]", or Unclosed '[' at the end of input
--DESCRIPTION--
A `[` literal that meets the statement's `;` (or a stray `{`) before its `]`
is php's parse error naming that token, expecting the innermost list's
closer once an element, a comma or nothing has been read, and nothing after
an operator or `=>`. At the end of the input it is the scanner's
"Unclosed '['", with the opening line when the input ends on another. A `}`
is the scanner's crossing. A closure, match or anonymous class body inside
the literal nests: its own `;` and braces are not the literal's end. Here
all of these were our own sentence, "Short array: Missing closing bracket".
Each snippet is linted in a process of its own through PHP_BINARY.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-short-array-' . getmypid();
@mkdir($dir);

$cases = [
    '$x = [1;',
    '$x = [1, ;',
    '$x = [;',
    '$x = [1 => 2;',
    'f([$a;',
    '$x = [[1;',
    '$x = [g(1, 2;',
    '$x = [1 + ;',
    '$x = [1 => ;',
    '$x = [(1;',
    '$x = [1 {',
    '$x = [1 }',
    '$x = [1)',
    '$x = [1, 2',
    "\$x = [\n1,\n2",
    '$x = [function () { return 1; }, 2;',
    '$x = [function (): ?\A\B { return 1; };',
    '$x = [new class { public $p; };',
    '$x = [match (1) { 1 => 2 };',
    '$x = [function () { if (1) { $y = 2; } else { $z = [3; } }];',
    '$x = [function () { return 1; }, 2',
];

$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src);
    $out = [];
    $rc = 0;
    exec(escapeshellarg(PHP_BINARY) . ' -l ' . escapeshellarg($file) . ' 2>&1', $out, $rc);
    $verdict = 'accepted';
    if (preg_match('/Parse error: +(.*) in .* on line (\d+)/', implode("\n", $out), $m)) {
        $verdict = $m[1] . ' (line ' . $m[2] . ')';
    } elseif ($rc !== 0) {
        $verdict = 'REFUSED: ' . implode(' | ', $out);
    }
    echo str_replace("\n", '\n', $src), "\n    ", $verdict, "\n";
    @unlink($file);
}
@rmdir($dir);
--EXPECT--
$x = [1;
    syntax error, unexpected token ";", expecting "]" (line 2)
$x = [1, ;
    syntax error, unexpected token ";", expecting "]" (line 2)
$x = [;
    syntax error, unexpected token ";", expecting "]" (line 2)
$x = [1 => 2;
    syntax error, unexpected token ";", expecting "]" (line 2)
f([$a;
    syntax error, unexpected token ";", expecting "]" (line 2)
$x = [[1;
    syntax error, unexpected token ";", expecting "]" (line 2)
$x = [g(1, 2;
    syntax error, unexpected token ";", expecting ")" (line 2)
$x = [1 + ;
    syntax error, unexpected token ";" (line 2)
$x = [1 => ;
    syntax error, unexpected token ";" (line 2)
$x = [(1;
    syntax error, unexpected token ";" (line 2)
$x = [1 {
    syntax error, unexpected token "{", expecting "]" (line 2)
$x = [1 }
    Unclosed '[' does not match '}' (line 2)
$x = [1)
    Unclosed '[' does not match ')' (line 2)
$x = [1, 2
    Unclosed '[' (line 2)
$x = [\n1,\n2
    Unclosed '[' on line 2 (line 4)
$x = [function () { return 1; }, 2;
    syntax error, unexpected token ";", expecting "]" (line 2)
$x = [function (): ?\A\B { return 1; };
    syntax error, unexpected token ";", expecting "]" (line 2)
$x = [new class { public $p; };
    syntax error, unexpected token ";", expecting "]" (line 2)
$x = [match (1) { 1 => 2 };
    syntax error, unexpected token ";", expecting "]" (line 2)
$x = [function () { if (1) { $y = 2; } else { $z = [3; } }];
    syntax error, unexpected token ";", expecting "]" (line 2)
$x = [function () { return 1; }, 2
    Unclosed '[' (line 2)
