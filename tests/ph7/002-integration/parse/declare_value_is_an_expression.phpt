--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A declare value is read as any expression, and an assignment continues only a variable
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-declare-expr-' . getmypid();
@mkdir($dir);

$cases = [
    'declare(a = f());',
    'declare(a = $x->y);',
    'declare(a = $x[1] = 2);',
    'declare(a = 1 ? 2 : 3);',
    'declare(a = new X);',
    'declare(a = match(1) { 1, 2 => 3 }, b = 2);',
    'declare(ticks = 1 = 2);',
    'declare(a = A::B = 1);',
    'declare(a = 1 ??= 2);',
    'declare(strict_types = 1 = ;',
    'declare(a = 1 += ;',
    'declare(a = $x = 1 = ;',
    'declare(a = 1 1);',
    'declare(a = 1 + );',
];

$n = 0;
foreach ($cases as $src) {
    $file = $dir . '/case' . $n++ . '.php';
    file_put_contents($file, "<?php\n" . $src . "\n");
    $out = [];
    $rc = 0;
    exec(escapeshellarg(PHP_BINARY) . ' -l ' . escapeshellarg($file) . ' 2>&1', $out, $rc);
    $verdict = 'accepted';
    if (preg_match('/(Fatal error|Parse error): +(.*) in .* on line (\d+)/', implode("\n", $out), $m)) {
        $verdict = $m[1] . ': ' . $m[2] . ' (line ' . $m[3] . ')';
    }
    echo $src, "\n    ", $verdict, "\n";
    @unlink($file);
}
@rmdir($dir);
--EXPECT--
declare(a = f());
    Fatal error: declare(a) value must be a literal (line 2)
declare(a = $x->y);
    Fatal error: declare(a) value must be a literal (line 2)
declare(a = $x[1] = 2);
    Fatal error: declare(a) value must be a literal (line 2)
declare(a = 1 ? 2 : 3);
    Fatal error: declare(a) value must be a literal (line 2)
declare(a = new X);
    Fatal error: declare(a) value must be a literal (line 2)
declare(a = match(1) { 1, 2 => 3 }, b = 2);
    Fatal error: declare(a) value must be a literal (line 2)
declare(ticks = 1 = 2);
    Parse error: syntax error, unexpected token "=", expecting "," or ")" (line 2)
declare(a = A::B = 1);
    Parse error: syntax error, unexpected token "=", expecting "," or ")" (line 2)
declare(a = 1 ??= 2);
    Parse error: syntax error, unexpected token "??=", expecting "," or ")" (line 2)
declare(strict_types = 1 = ;
    Parse error: syntax error, unexpected token "=", expecting "," or ")" (line 2)
declare(a = 1 += ;
    Parse error: syntax error, unexpected token "+=", expecting "," or ")" (line 2)
declare(a = $x = 1 = ;
    Parse error: syntax error, unexpected token "=", expecting "," or ")" (line 2)
declare(a = 1 1);
    Parse error: syntax error, unexpected integer "1", expecting "," or ")" (line 2)
declare(a = 1 + );
    Parse error: syntax error, unexpected token ")" (line 2)
