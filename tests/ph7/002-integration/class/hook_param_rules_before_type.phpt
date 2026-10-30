--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A set hook's parameter rules are asked before its type compiles
--FILE--
<?php
$cases = [
    'class B { public $p { set(int|int $v) {} } }',
    'class B { public $p { set(void $v) {} } }',
    'class B { public $p { set(int|int $a, $b) {} } }',
    'class B { public $p { set(int|int &$v) {} } }',
    'class B { public $p { set(int|int $v = 1) {} } }',
    'class B { public int $p { set(void $v) {} } }',
    'class B { public int $p { set(string $v) {} } }',
    'class B { public $p { set(int $v) {} } } $x = ;',
    'class B { public $p { set($v) {} } } echo "ran\n";',
];
$dir = sys_get_temp_dir() . '/phl-hookshape-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace('/ in \S+ on line (\d+)/', ' @$1', $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
class B { public $p { set(int|int $v) {} } } => [Fatal error: Type of parameter $v of hook B::$p::set must be compatible with property type @2|Stack trace:|#0 {main}] 255
class B { public $p { set(void $v) {} } } => [Fatal error: Type of parameter $v of hook B::$p::set must be compatible with property type @2|Stack trace:|#0 {main}] 255
class B { public $p { set(int|int $a, $b) {} } } => [Fatal error: set hook of property B::$p must accept exactly one parameters @2|Stack trace:|#0 {main}] 255
class B { public $p { set(int|int &$v) {} } } => [Fatal error: Parameter $v of set hook B::$p must not be pass-by-reference @2|Stack trace:|#0 {main}] 255
class B { public $p { set(int|int $v = 1) {} } } => [Fatal error: Parameter $v of set hook B::$p must not have a default value @2|Stack trace:|#0 {main}] 255
class B { public int $p { set(void $v) {} } } => [Fatal error: void cannot be used as a parameter type @2|Stack trace:|#0 {main}] 255
class B { public int $p { set(string $v) {} } } => [Fatal error: Type of parameter $v of hook B::$p::set must be compatible with property type @2|Stack trace:|#0 {main}] 255
class B { public $p { set(int $v) {} } } $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
class B { public $p { set($v) {} } } echo "ran\n"; => [ran] 0
