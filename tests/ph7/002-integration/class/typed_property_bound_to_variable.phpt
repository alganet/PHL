--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A typed property bound by reference to a variable checks writes through that variable
--FILE--
<?php
class C { public int $n = 0; }
$c = new C; $x = 1;
$c->n = &$x;
try { $x = 'nope'; } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
var_dump($c->n, $x);
$y = 5; $r = &$c->n; 
try { $r = 'bad'; } catch (TypeError $e) { echo $e->getMessage(), "\n"; }

class C2 { public int $n = 0; public ?string $s = null; }
for ($i = 0; $i < 50; $i++) {
    $c = new C2; $x = $i; $c->n = &$x;
    $y = "z"; $c->s = &$y;
    $y2 = 0; $c->n = &$y2; $y2 = 3;
    try { $x = 'bad'; } catch (TypeError $e) {}
    unset($c); $x = 'free now';
    $e = new C2; $q = 1; $e->n = &$q; $e2 = $e; unset($e, $e2); $q = 'fine';
}
$arr = [new C2, new C2]; $v = 1;
foreach ($arr as $o) { $o->n = &$v; }
try { $v = []; } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
unset($arr, $o);
echo "done\n";

--EXPECT--
Cannot assign string to reference held by property C::$n of type int
int(1)
int(1)
Cannot assign string to reference held by property C::$n of type int
Cannot assign array to reference held by property C2::$n of type int
done
