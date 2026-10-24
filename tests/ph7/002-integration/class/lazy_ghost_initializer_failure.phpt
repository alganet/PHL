--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An initializer that throws, or returns a value, through initializeLazyObject() or a property read leaves the ghost lazy
--FILE--
<?php
class E { public $a = 1; }
$r = new ReflectionClass(E::class);
$g = $r->newLazyGhost(function ($o) { throw new LogicException('init failed'); });
try { $r->initializeLazyObject($g); } catch (LogicException $e) { echo "caught: ", $e->getMessage(), "\n"; }
var_dump($r->isUninitializedLazyObject($g));
$h = $r->newLazyGhost(fn($o) => 5);
try { $r->initializeLazyObject($h); } catch (TypeError $e) { echo "caught: ", $e->getMessage(), "\n"; }
try { $h->a; } catch (TypeError $e) { echo "caught: ", $e->getMessage(), "\n"; }
var_dump($r->isUninitializedLazyObject($h));
echo "end\n";

--EXPECT--
caught: init failed
bool(true)
caught: Lazy object initializer must return NULL or no value
caught: Lazy object initializer must return NULL or no value
bool(true)
end
