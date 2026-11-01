--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
clone($lazy, [...]) initializes the lazy object as the clone operator does
--FILE--
<?php
class C { public $a = 1; }
$r = new ReflectionClass(C::class);
$o = $r->newLazyGhost(function ($o) { echo "init\n"; });
$c = clone $o;
var_dump($r->isUninitializedLazyObject($o), $r->isUninitializedLazyObject($c));
$o2 = $r->newLazyGhost(function ($o) { echo "init2\n"; });
$c2 = clone($o2, ["a" => 5]);
var_dump($r->isUninitializedLazyObject($o2), $r->isUninitializedLazyObject($c2), $c2->a);


$p = $r->newLazyProxy(function ($o) { throw new Exception("no"); });
try { $c = clone($p, ["a" => 2]); var_dump($c); } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; }
try { $c = clone $p; } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; }
$g = $r->newLazyGhost(function ($o) { throw new Exception("ghost"); });
try { $c = clone($g, ["a" => 2]); } catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; }
echo "end\n";
--EXPECT--
init
bool(false)
bool(false)
init2
bool(false)
bool(false)
int(5)
caught no
caught no
caught ghost
end
