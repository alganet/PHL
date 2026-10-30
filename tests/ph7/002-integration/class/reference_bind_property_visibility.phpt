--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Binding a reference to a property php has no slot for is refused: out of scope, or answered by __get
--FILE--
<?php
$cases = [
    'class C { protected $y = 1; } $c = new C; $c->y =& $r; echo "not reached";',
    'class C { private $y = 1; } $c = new C; try { $c->y =& $r; } catch (Error $e) { echo $e->getMessage(), "\n"; } $r = 5; var_dump($c);',
    'class C { protected static $y = 1; } $c = new C; try { $c->y =& $r; } catch (Error $e) { echo $e->getMessage(), "\n"; }',
    'class C { protected static $y = 1; } try { C::$y =& $r; } catch (Error $e) { echo $e->getMessage(), "\n"; } $r = 2; var_dump((new ReflectionProperty("C", "y"))->getValue());',
    'class C { private static $y = 1; } class D extends C { static function f() { $r = 1; static::$y =& $r; } } try { D::f(); } catch (Error $e) { echo $e->getMessage(), "\n"; }',
    'class C { protected $y = 1; function f() { $r = 2; $this->y =& $r; $r = 3; return $this->y; } } var_dump((new C)->f());',
    'class P { protected $y = 1; } class C extends P { function f($o) { $r = 2; $o->y =& $r; $r = 4; var_dump($o); } } (new C)->f(new P);',
    'class C { protected static $y = 1; } class D extends C { static function f() { $r = 7; C::$y =& $r; $r = 8; var_dump(C::$y); } } D::f();',
    'class C { protected $y = 1; function __get($n) { echo "get $n\n"; return 1; } } $c = new C; $c->y =& $r; echo "not reached";',
    'class C { private $x; function &__get($n) { echo "get $n\n"; return $this->x; } } $c = new C; $y = 5; try { $c->x =& $y; } catch (Error $e) { echo $e->getMessage(), "\n"; }',
    'class C { function __get($n) { echo "get $n\n"; return new stdClass; } } $c = new C; try { $c->missing =& $r; } catch (Error $e) { echo $e->getMessage(), "\n"; }',
    '#[AllowDynamicProperties] class C { function __get($n) { echo "get $n\n"; return [1]; } } $c = new C; try { $c->y =& $r; } catch (Error $e) { echo $e->getMessage(), "\n"; } var_dump($c);',
    'class C { protected $y = 1; function __get($n) { throw new Exception("from __get"); } } $c = new C; try { $c->y =& $r; } catch (Exception $e) { echo $e->getMessage(), "\n"; }',
];
$dir = sys_get_temp_dir() . '/phl-refvis-' . getmypid();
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
class C { protected $y = 1; } $c = new C; $c->y =& $r; echo "not reached"; => [Fatal error: Uncaught Error: Cannot access protected property C::$y @2|Stack trace:|#0 {main}|  thrown @2] 255
class C { private $y = 1; } $c = new C; try { $c->y =& $r; } catch (Error $e) { echo $e->getMessage(), "\n"; } $r = 5; var_dump($c); => [Cannot access private property C::$y|object(C)#1 (1) {|  ["y":"C":private]=>|  int(1)|}] 0
class C { protected static $y = 1; } $c = new C; try { $c->y =& $r; } catch (Error $e) { echo $e->getMessage(), "\n"; } => [Cannot access protected property C::$y] 0
class C { protected static $y = 1; } try { C::$y =& $r; } catch (Error $e) { echo $e->getMessage(), "\n"; } $r = 2; var_dump((new ReflectionProperty("C", "y"))->getValue()); => [Cannot access protected property C::$y|int(1)] 0
class C { private static $y = 1; } class D extends C { static function f() { $r = 1; static::$y =& $r; } } try { D::f(); } catch (Error $e) { echo $e->getMessage(), "\n"; } => [Cannot access private property D::$y] 0
class C { protected $y = 1; function f() { $r = 2; $this->y =& $r; $r = 3; return $this->y; } } var_dump((new C)->f()); => [int(3)] 0
class P { protected $y = 1; } class C extends P { function f($o) { $r = 2; $o->y =& $r; $r = 4; var_dump($o); } } (new C)->f(new P); => [object(P)#2 (1) {|  ["y":protected]=>|  &int(4)|}] 0
class C { protected static $y = 1; } class D extends C { static function f() { $r = 7; C::$y =& $r; $r = 8; var_dump(C::$y); } } D::f(); => [int(8)] 0
class C { protected $y = 1; function __get($n) { echo "get $n\n"; return 1; } } $c = new C; $c->y =& $r; echo "not reached"; => [get y|Notice: Indirect modification of overloaded property C::$y has no effect @2|Fatal error: Uncaught Error: Cannot assign by reference to overloaded object @2|Stack trace:|#0 {main}|  thrown @2] 255
class C { private $x; function &__get($n) { echo "get $n\n"; return $this->x; } } $c = new C; $y = 5; try { $c->x =& $y; } catch (Error $e) { echo $e->getMessage(), "\n"; } => [get x|Cannot assign by reference to overloaded object] 0
class C { function __get($n) { echo "get $n\n"; return new stdClass; } } $c = new C; try { $c->missing =& $r; } catch (Error $e) { echo $e->getMessage(), "\n"; } => [get missing|Cannot assign by reference to overloaded object] 0
#[AllowDynamicProperties] class C { function __get($n) { echo "get $n\n"; return [1]; } } $c = new C; try { $c->y =& $r; } catch (Error $e) { echo $e->getMessage(), "\n"; } var_dump($c); => [get y|Notice: Indirect modification of overloaded property C::$y has no effect @2|Cannot assign by reference to overloaded object|object(C)#1 (0) {|}] 0
class C { protected $y = 1; function __get($n) { throw new Exception("from __get"); } } $c = new C; try { $c->y =& $r; } catch (Exception $e) { echo $e->getMessage(), "\n"; } => [from __get] 0
