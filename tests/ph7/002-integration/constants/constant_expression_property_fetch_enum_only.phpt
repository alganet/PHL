--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A constant expression fetches properties of enum cases only
--FILE--
<?php
$cases = [
    'class A { public $p = 42; } const X = (new A)->p; echo "not reached";',
    'class A { public $p = 42; } const X = (new A)?->p;',
    'class A { public $p = 42; } class C { public function __construct(public $v) {} } const X = new C((new A)->p);',
    'class A { public $p = 42; } function f($a = (new A)->p) { return $a; } try { f(); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }',
    'class A { public $p = 42; } #[Attribute] class At { function __construct($a) {} } #[At((new A)->p)] class X {} try { (new ReflectionClass("X"))->getAttributes()[0]->newInstance(); } catch (Error $e) { echo $e->getMessage(), "\n"; }',
    'enum E: string { case A = "a"; const X = self::A->value; } var_dump(E::X);',
    'enum E: int { case A = 1; } class C { public $p = E::A->value; const K = E::A->name; } var_dump((new C)->p, C::K);',
    'enum E: int { case A = 1; } function f($a = E::A->value) { return $a; } var_dump(f());',
    'const X = null?->p; var_dump(X);',
    'class A { public $p = 3; } function g() { static $s = (new A)->p; return $s; } var_dump(g());',
    'class A { public $p = 3; } const F = static function () { return (new A)->p; }; var_dump((F)());',
];
$dir = sys_get_temp_dir() . '/phl-cprop-' . getmypid();
@mkdir($dir);
foreach ($cases as $src) {
    file_put_contents("$dir/t.php", "<?php\n$src\n");
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 ' . escapeshellarg("$dir/t.php") . ' 2>&1', $out, $rc);
    $out = array_values(array_filter(array_map(fn($l) => preg_replace(['/ in \S+ on line (\d+)/', '/ in \S+:(\d+)$/'], [' @$1', ' @$1'], $l), $out), fn($l) => $l !== ''));
    echo $src, " => [", implode("|", $out), "] ", $rc, "\n";
}
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
class A { public $p = 42; } const X = (new A)->p; echo "not reached"; => [Fatal error: Uncaught Error: Fetching properties on non-enums in constant expressions is not allowed @2|Stack trace:|#0 {main}|  thrown @2] 255
class A { public $p = 42; } const X = (new A)?->p; => [Fatal error: Uncaught Error: Fetching properties on non-enums in constant expressions is not allowed @2|Stack trace:|#0 {main}|  thrown @2] 255
class A { public $p = 42; } class C { public function __construct(public $v) {} } const X = new C((new A)->p); => [Fatal error: Uncaught Error: Fetching properties on non-enums in constant expressions is not allowed @2|Stack trace:|#0 {main}|  thrown @2] 255
class A { public $p = 42; } function f($a = (new A)->p) { return $a; } try { f(); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } => [Error: Fetching properties on non-enums in constant expressions is not allowed] 0
class A { public $p = 42; } #[Attribute] class At { function __construct($a) {} } #[At((new A)->p)] class X {} try { (new ReflectionClass("X"))->getAttributes()[0]->newInstance(); } catch (Error $e) { echo $e->getMessage(), "\n"; } => [Fetching properties on non-enums in constant expressions is not allowed] 0
enum E: string { case A = "a"; const X = self::A->value; } var_dump(E::X); => [string(1) "a"] 0
enum E: int { case A = 1; } class C { public $p = E::A->value; const K = E::A->name; } var_dump((new C)->p, C::K); => [int(1)|string(1) "A"] 0
enum E: int { case A = 1; } function f($a = E::A->value) { return $a; } var_dump(f()); => [int(1)] 0
const X = null?->p; var_dump(X); => [NULL] 0
class A { public $p = 3; } function g() { static $s = (new A)->p; return $s; } var_dump(g()); => [int(3)] 0
class A { public $p = 3; } const F = static function () { return (new A)->p; }; var_dump((F)()); => [int(3)] 0
