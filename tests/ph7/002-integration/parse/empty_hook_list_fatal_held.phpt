--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty property hook list loses to a syntax error after it
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-empty-hooks-' . getmypid();
@mkdir($dir);

$cases = [
    'class P { public int $x { } => $this -> x ; set => $value * 2 ; get }',
    'class P { public int $x { } 1 }',
    'class P { public int $x { } ; }',
    'class P { public int $x { } public $y; }',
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
class P { public int $x { } => $this -> x ; set => $value * 2 ; get }
    Parse error: syntax error, unexpected token "=>", expecting "function" (line 2)
class P { public int $x { } 1 }
    Parse error: syntax error, unexpected integer "1", expecting "function" (line 2)
class P { public int $x { } ; }
    Parse error: syntax error, unexpected token ";", expecting "function" (line 2)
class P { public int $x { } public $y; }
    Fatal error: Property hook list must not be empty (line 2)
