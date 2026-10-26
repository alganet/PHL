--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A promoted property outside a constructor is refused only once the file parsed
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-promo-held-' . getmypid();
@mkdir($dir);

$cases = [
    'class A { function f( public __construct int $x ) {} }',
    'class A { function f( public $x, $y $z ) {} }',
    'class A { function f( $x { get => 1; } $y ) {} }',
    'abstract class A { abstract function __construct( public $x $y ); }',
    'class A { function f( public $x ) {} function g( { } }',
    'class A { function f( public $x ) {} }',
    'class A { function __construct( public $x ) {} }',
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
class A { function f( public __construct int $x ) {} }
    syntax error, unexpected identifier "int", expecting variable (line 2)
class A { function f( public $x, $y $z ) {} }
    syntax error, unexpected variable "$z", expecting ")" (line 2)
class A { function f( $x { get => 1; } $y ) {} }
    syntax error, unexpected variable "$y", expecting ")" (line 2)
abstract class A { abstract function __construct( public $x $y ); }
    syntax error, unexpected variable "$y", expecting ")" (line 2)
class A { function f( public $x ) {} function g( { } }
    syntax error, unexpected token "{", expecting variable (line 2)
class A { function f( public $x ) {} }
    Cannot declare promoted property outside a constructor (line 2)
class A { function __construct( public $x ) {} }
    accepted
