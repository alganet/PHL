--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class member php refuses after parsing loses to a syntax error later in the body
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-member-fatal-' . getmypid();
@mkdir($dir);

$cases = [
    'interface I { const C = $x ; public function f ( int 1 ) : void ; }',
    'class A { const C = new B; function f( }',
    'class A { public int $p = "a"; function f( }',
    'class A { public $p = $x; const D = 1 1; }',
    'class A { const C = $x; public $q = 1; }',
    'class A { public int $p = "a"; }',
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
interface I { const C = $x ; public function f ( int 1 ) : void ; }
    syntax error, unexpected integer "1", expecting variable (line 2)
class A { const C = new B; function f( }
    Unclosed '(' does not match '}' (line 2)
class A { public int $p = "a"; function f( }
    Unclosed '(' does not match '}' (line 2)
class A { public $p = $x; const D = 1 1; }
    syntax error, unexpected integer "1", expecting "," or ";" (line 2)
class A { const C = $x; public $q = 1; }
    Constant expression contains invalid operations (line 2)
class A { public int $p = "a"; }
    Cannot use string as default value for property A::$p of type int (line 2)
