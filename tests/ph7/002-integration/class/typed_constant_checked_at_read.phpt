--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A typed class constant php could not fold is type-checked when it is read, a TypeError there, not a fatal at the declaration
--FILE--
<?php
class K { const int X = P::Y; const int Z = 5; }
class P { const Y = "s"; }
foreach ([fn() => K::X, fn() => constant('K::X'), fn() => (new ReflectionClassConstant('K', 'X'))->getValue(), fn() => K::X, fn() => K::Z] as $i => $f) {
    try { var_dump($f()); } catch (TypeError $e) { echo $i, ": ", $e->getMessage(), "\n"; }
}
class Base { const int B = Later::V; }
class Child extends Base {}
class Later { const V = []; }
try { echo Child::B; } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
echo "end\n";
?>
--EXPECT--
0: Cannot assign string to class constant K::X of type int
1: Cannot assign string to class constant K::X of type int
2: Cannot assign string to class constant K::X of type int
3: Cannot assign string to class constant K::X of type int
int(5)
Cannot assign array to class constant Base::B of type int
end
