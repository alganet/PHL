--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A lazy ghost's initializer is called from the line that touched the object
--INI--
zend.exception_ignore_args=0
--FILE--
<?php
class C { public $a; public $b; }
function trace($e) { echo str_replace(__FILE__, "self", $e->getTraceAsString()), "\n==\n"; }
$r = new ReflectionClass(C::class);
$mk = fn() => $r->newLazyGhost(function ($o) { throw new Exception('ghost'); });
$g = $mk(); try { $g->a = 1; } catch (Exception $e) { trace($e); }
$g = $mk(); try { echo $g->a; } catch (Exception $e) { trace($e); }
$g = $mk(); try { $r->initializeLazyObject($g); } catch (Exception $e) { trace($e); }
$g = $mk(); try { var_dump($g); } catch (Exception $e) { trace($e); }
$g = $mk(); try { foreach ($g as $v) {} } catch (Exception $e) { trace($e); }
$g = $mk(); try { $x = clone $g; } catch (Exception $e) { trace($e); }
$g = $mk(); try { json_encode($g); } catch (Exception $e) { trace($e); }
$g = $mk(); try { (array) $g; echo "cast ok\n"; } catch (Exception $e) { trace($e); }
$g = $mk(); try { isset($g->a); echo "isset\n"; } catch (Exception $e) { trace($e); }
--EXPECT--
#0 self(6): {closure:{closure:self:5}:5}(Object(C))
#1 {main}
==
#0 self(7): {closure:{closure:self:5}:5}(Object(C))
#1 {main}
==
#0 [internal function]: {closure:{closure:self:5}:5}(Object(C))
#1 self(8): ReflectionClass->initializeLazyObject(Object(C))
#2 {main}
==
lazy ghost object(C)#7 (0) {
}
#0 self(10): {closure:{closure:self:5}:5}(Object(C))
#1 {main}
==
#0 self(11): {closure:{closure:self:5}:5}(Object(C))
#1 {main}
==
#0 [internal function]: {closure:{closure:self:5}:5}(Object(C))
#1 self(12): json_encode(Object(C))
#2 {main}
==
cast ok
#0 self(14): {closure:{closure:self:5}:5}(Object(C))
#1 {main}
==
