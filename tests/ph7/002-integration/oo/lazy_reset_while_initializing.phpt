--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An object cannot be reset as lazy while its initializer runs
--FILE--
<?php
class C { public int $a; }
$r = new ReflectionClass(C::class);
$o = $r->newLazyGhost(function ($o) {});
try { $r->resetAsLazyGhost($o, function () {}); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
$p = $r->newLazyProxy(function () { return new C; });
try { $r->resetAsLazyProxy($p, function () { return new C; }); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
$r->initializeLazyObject($p);
$r->resetAsLazyProxy($p, function () { echo "again\n"; return new C; });
var_dump($r->isUninitializedLazyObject($p));
$g = new C;
$r->resetAsLazyGhost($g, function ($o) use ($r) {
    try { $r->resetAsLazyGhost($o, function () {}); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
    try { $r->resetAsLazyProxy($o, function () {}); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
});
$r->initializeLazyObject($g);
$q = new C;
$r->resetAsLazyProxy($q, function ($o) use ($r) {
    try { $r->resetAsLazyGhost($o, function () {}); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
    return new C;
});
$r->initializeLazyObject($q);
echo "end\n";
--EXPECT--
ReflectionException: Object is already lazy
ReflectionException: Object is already lazy
bool(true)
Error: Can not reset an object while it is being initialized
Error: Can not reset an object while it is being initialized
Error: Can not reset an object while it is being initialized
end
