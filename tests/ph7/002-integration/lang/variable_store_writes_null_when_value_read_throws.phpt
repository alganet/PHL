--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
`$x = $u` writes NULL before an error handler's throw on $u leaves, as php does
--DESCRIPTION--
php's ASSIGN reads a plain-variable value itself, and an error handler that
throws on its `Undefined variable` does not stop the assignment: $x becomes
NULL (through a reference too), and the exception leaves after the store. A
typed reference's own TypeError is the one that leaves. Here the throw was
routed at the read and $x kept its old value.
--FILE--
<?php
set_error_handler(function($n, $m) { throw new Exception($m); });
function show($e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
function a() { $x = 1; $y = 2; try { $x = $y = $u; } catch (Exception $e) { show($e); } var_dump($x, $y); }
function b() { $x = 1; try { echo ($x = $u), "never\n"; } catch (Exception $e) { show($e); } var_dump($x); }
function c() { $x = 1; $r = &$x; try { $x = $u; } catch (Exception $e) { show($e); } var_dump($r); }
class T { public int $n = 3; }
function d() { $o = new T; $r = &$o->n; try { $r = $u; } catch (Throwable $e) { show($e); } var_dump($o->n); }
function e() { $x = 1; try { $x = $u; } finally { echo "finally "; var_dump($x); } }
function g() { $x = 1; try { $x = $u ?? 7; } catch (Exception $e) { show($e); } var_dump($x); }
function h() { foreach ([1, 2] as $i) { try { $x = $u; } catch (Exception $e) { show($e); } var_dump($x); unset($x); } }
function gen() { $x = 1; try { $x = $u; } catch (Exception $e) { show($e); } yield $x; }
a(); b(); c(); d();
try { e(); } catch (Exception $e) { echo "outer "; show($e); }
g(); h();
foreach (gen() as $v) var_dump($v);
$gx = 1; try { $gx = $gu; } catch (Exception $e) { show($e); } var_dump($gx);
set_error_handler(function($n, $m) { echo "[$m]\n"; return true; });
$q = $nope; var_dump($q);
echo "done\n";
--EXPECT--
Exception: Undefined variable $u
int(1)
NULL
Exception: Undefined variable $u
NULL
Exception: Undefined variable $u
NULL
TypeError: Cannot assign null to reference held by property T::$n of type int
int(3)
finally NULL
outer Exception: Undefined variable $u
int(7)
Exception: Undefined variable $u
NULL
Exception: Undefined variable $u
NULL
Exception: Undefined variable $u
NULL
Exception: Undefined variable $gu
NULL
[Undefined variable $nope]
NULL
done
