--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A magic method parameter must admit the type the engine passes
--FILE--
<?php
$cases = [
    'class Foo { function __get(int $name) {} }',
    'class Foo { function __set(\\Countable $name, $value) {} }',
    'class Foo { function __call(string $n, string $a) {} }',
    'class Foo { static function __callStatic(int $n, array $a) {} }',
    'class Foo { function __unserialize(object $d) {} }',
    'class Foo { static function __set_state(string $p) {} }',
    'class Foo { function __get(int $name) {} } $x = ;',
    'class Foo { function __get(string|int $n) { return $n; } function __call(string $n, iterable $a) { return count($a); } function __isset(mixed $n) { return true; } } $f = new Foo; echo $f->x, $f->m(1, 2), isset($f->y) ? "y" : "n", "\n";',
];
$dir = sys_get_temp_dir() . '/phl-magicarg-' . getmypid();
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
class Foo { function __get(int $name) {} } => [Fatal error: Foo::__get(): Parameter #1 ($name) must be of type string when declared @2|Stack trace:|#0 {main}] 255
class Foo { function __set(\Countable $name, $value) {} } => [Fatal error: Foo::__set(): Parameter #1 ($name) must be of type string when declared @2|Stack trace:|#0 {main}] 255
class Foo { function __call(string $n, string $a) {} } => [Fatal error: Foo::__call(): Parameter #2 ($a) must be of type array when declared @2|Stack trace:|#0 {main}] 255
class Foo { static function __callStatic(int $n, array $a) {} } => [Fatal error: Foo::__callStatic(): Parameter #1 ($n) must be of type string when declared @2|Stack trace:|#0 {main}] 255
class Foo { function __unserialize(object $d) {} } => [Fatal error: Foo::__unserialize(): Parameter #1 ($d) must be of type array when declared @2|Stack trace:|#0 {main}] 255
class Foo { static function __set_state(string $p) {} } => [Fatal error: Foo::__set_state(): Parameter #1 ($p) must be of type array when declared @2|Stack trace:|#0 {main}] 255
class Foo { function __get(int $name) {} } $x = ; => [Parse error: syntax error, unexpected token ";" @2] 255
class Foo { function __get(string|int $n) { return $n; } function __call(string $n, iterable $a) { return count($a); } function __isset(mixed $n) { return true; } } $f = new Foo; echo $f->x, $f->m(1, 2), isset($f->y) ? "y" : "n", "\n"; => [x2y] 0
