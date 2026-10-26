--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property in an enum is refused only once the file parsed
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-enum-prop-' . getmypid();
@mkdir($dir);

$cases = [
    'enum E { public $p l ; }',
    'enum E { var $p = 1 2 ; }',
    'enum E { public $p ; function f( { } }',
    'enum E { public $p ; }',
    'enum E { case A; public static $p; }',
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
enum E { public $p l ; }
    syntax error, unexpected identifier "l", expecting "," or ";" (line 2)
enum E { var $p = 1 2 ; }
    syntax error, unexpected integer "2", expecting "," or ";" (line 2)
enum E { public $p ; function f( { } }
    syntax error, unexpected token "{", expecting variable (line 2)
enum E { public $p ; }
    Enum E cannot include properties (line 2)
enum E { case A; public static $p; }
    Enum E cannot include properties (line 2)
