--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
`$o->p = $u` writes NULL before an error handler's throw on $u leaves, as php does
--DESCRIPTION--
php's property and static-property assignments read a plain-variable value
themselves, and an error handler that throws on its `Undefined variable` does
not stop them: the property becomes NULL and the exception leaves after the
store. While it is pending php calls no user code (no `__set`, no second
handler call), a typed property that refuses NULL keeps its value with no
TypeError, and an error the store raises itself (a null receiver, a typed
reference, a string offset) takes the pending exception as its previous.
Here the throw was routed at the value's load and the store never ran.
--FILE--
<?php
set_error_handler(function($n, $m) { echo "[handler: $m]\n"; throw new Exception($m); });
function show($e) { echo get_class($e), ": ", $e->getMessage(), $e->getPrevious() ? " (prev " . $e->getPrevious()->getMessage() . ")" : "", "\n"; }
class T { public int $n = 3; }
class P { public $p = 1; public int $t = 1; public ?int $n = 1; public static $s = 1; public static int $st = 1; }
class D { }
class S { public function __set($k, $v) { echo "__set $k ", var_export($v, true), "\n"; } }
class R { public readonly int $r; function __construct() {} }
$o = new P;
try { $o->p = $u; } catch (Throwable $e) { show($e); } var_dump($o->p);
try { $o->t = $u; } catch (Throwable $e) { show($e); } var_dump($o->t);
try { $o->n = $u; } catch (Throwable $e) { show($e); } var_dump($o->n);
try { P::$s = $u; } catch (Throwable $e) { show($e); } var_dump(P::$s);
try { P::$st = $u; } catch (Throwable $e) { show($e); } var_dump(P::$st);
$s = new S; try { $s->q = $u; } catch (Throwable $e) { show($e); }
$n = null; try { $n->q = $u; } catch (Throwable $e) { show($e); }
try { $undefObj->q = $u; } catch (Throwable $e) { show($e); }
$std = new stdClass; try { $std->{'a'} = $u; } catch (Throwable $e) { show($e); } var_dump((array)$std);
$k = 'p'; try { $o->$k = $u; } catch (Throwable $e) { show($e); } var_dump($o->p);
$o->p = 5; try { $o->p = $o->p = $u; } catch (Throwable $e) { show($e); } var_dump($o->p);

$o = new T; $r = &$o->n; try { $r = $u; } catch (Throwable $e) { echo get_class($e), " ", $e->getMessage(), " prev=", $e->getPrevious() ? $e->getPrevious()->getMessage() : '-', "\n"; } var_dump($o->n);
$a = 'str'; try { $a[0] = $u; } catch (Throwable $e) { echo get_class($e), " ", $e->getMessage(), " prev=", $e->getPrevious() ? $e->getPrevious()->getMessage() : '-', "\n"; }
--EXPECT--
[handler: Undefined variable $u]
Exception: Undefined variable $u
NULL
[handler: Undefined variable $u]
Exception: Undefined variable $u
int(1)
[handler: Undefined variable $u]
Exception: Undefined variable $u
NULL
[handler: Undefined variable $u]
Exception: Undefined variable $u
NULL
[handler: Undefined variable $u]
Exception: Undefined variable $u
int(1)
[handler: Undefined variable $u]
Exception: Undefined variable $u
[handler: Undefined variable $u]
Error: Attempt to assign property "q" on null (prev Undefined variable $u)
[handler: Undefined variable $u]
Error: Attempt to assign property "q" on null (prev Undefined variable $u)
[handler: Undefined variable $u]
Exception: Undefined variable $u
array(1) {
  ["a"]=>
  NULL
}
[handler: Undefined variable $u]
Exception: Undefined variable $u
NULL
[handler: Undefined variable $u]
Exception: Undefined variable $u
NULL
[handler: Undefined variable $u]
TypeError Cannot assign null to reference held by property T::$n of type int prev=Undefined variable $u
int(3)
[handler: Undefined variable $u]
Error Cannot assign an empty string to a string offset prev=Undefined variable $u
