--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The object a property write reaches through is fetched for writing
--DESCRIPTION--
php fetches the container of a property write -- `$o->a` in `$o->a->b = v`, in
a reference, a by-reference argument, `??=`, `++`, `.=` or a destructuring
target -- for writing. A missing property there is created as null, silently
(after "Undefined property" for a read-modify-write), and the write then refuses
on that null. This engine read the container: it warned "Undefined property" and
created nothing. An object held there is only a handle, so a readonly, hooked,
magic or uninitialized typed property answers as it does for a read.
--FILE--
<?php
/* php fetches the OBJECT a property write reaches through for writing as well:
 * a missing property on the way is created -- as null, never as an object -- and
 * the write then refuses on that null. A read-modify-write warns first. An
 * object held there is only a handle, so a readonly, hooked, magic or typed
 * property answers as it does for a read. */
#[AllowDynamicProperties] class M { private $d = []; function __get($n) { echo "[get $n]"; return $this->d[$n] ??= new stdClass; } }
class R { public function __construct(public readonly stdClass $ro) {} }
class T { public stdClass $t; public ?stdClass $n = null; }
class H { private stdClass $back; public stdClass $h { get { echo "[hook]"; return $this->back ??= new stdClass; } } }
function t($label, $f) {
    echo "$label: ";
    $q = new stdClass;
    $q->a = new stdClass;
    try { $f($q); echo "ok\n"; }
    catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
    echo "  ", json_encode($q), "\n";
}
set_error_handler(function ($no, $msg) { echo "[warning: $msg] "; return true; });
t('assign', function ($q) { $q->a->b->c = 1; });
t('deeper', function ($q) { $q->a->b->c->d = 1; });
t('reference', function ($q) { $r = &$q->a->b->c; });
t('by-ref argument', function ($q) { $f = function (&$x) {}; $f($q->a->b->c); });
t('foreach by reference', function ($q) { foreach ($q->a->b->c as &$v) {} });
t('??=', function ($q) { $q->a->b->c ??= 1; });
t('++', function ($q) { $q->a->b->c++; });
t('.=', function ($q) { $q->a->b->c .= 'x'; });
t('element ++ under a missing array', function ($q) { $q->a->arr['k']++; });
t('element .= under a missing array', function ($q) { $q->a->arr['k'] .= 'x'; });
t('list target', function ($q) { [$q->a->b->c] = [1]; });
t('list() target', function ($q) { list($q->a->b->c) = [1]; });
t('keyed list target', function ($q) { ['k' => $q->a->b->c] = ['k' => 1]; });
t('existing chain', function ($q) { $q->a->b = new stdClass; $q->a->b->c = 2; });
t('readonly holder', function ($q) { $r = new R(new stdClass); $r->ro->x = 1; $q->ro = $r->ro; });
t('uninitialized typed holder', function ($q) { $t = new T; $t->t->x = 1; });
t('null typed holder', function ($q) { $t = new T; $t->n->x = 1; });
t('hooked holder', function ($q) { $h = new H; $h->h->x = 1; $q->h = $h->h; });
t('magic holder', function ($q) { $m = new M; $m->x->y = 1; $q->m = $m->x; });
t('array holder', function ($q) { $q->a->list = []; $q->a->list->x = 1; });
t('string holder', function ($q) { $q->a->s = 'str'; $q->a->s->x = 1; });
?>
--EXPECT--
assign: Error: Attempt to assign property "c" on null
  {"a":{"b":null}}
deeper: Error: Attempt to modify property "c" on null
  {"a":{"b":null}}
reference: Error: Attempt to modify property "c" on null
  {"a":{"b":null}}
by-ref argument: Error: Attempt to modify property "c" on null
  {"a":{"b":null}}
foreach by reference: Error: Attempt to modify property "c" on null
  {"a":{"b":null}}
??=: Error: Attempt to assign property "c" on null
  {"a":{"b":null}}
++: [warning: Undefined property: stdClass::$b] Error: Attempt to increment/decrement property "c" on null
  {"a":{"b":null}}
.=: [warning: Undefined property: stdClass::$b] Error: Attempt to assign property "c" on null
  {"a":{"b":null}}
element ++ under a missing array: [warning: Undefined property: stdClass::$arr] [warning: Undefined array key "k"] ok
  {"a":{"arr":{"k":1}}}
element .= under a missing array: [warning: Undefined property: stdClass::$arr] [warning: Undefined array key "k"] ok
  {"a":{"arr":{"k":"x"}}}
list target: Error: Attempt to assign property "c" on null
  {"a":{"b":null}}
list() target: Error: Attempt to assign property "c" on null
  {"a":{"b":null}}
keyed list target: Error: Attempt to assign property "c" on null
  {"a":{"b":null}}
existing chain: ok
  {"a":{"b":{"c":2}}}
readonly holder: ok
  {"a":{},"ro":{"x":1}}
uninitialized typed holder: Error: Attempt to assign property "x" on null
  {"a":{}}
null typed holder: Error: Attempt to assign property "x" on null
  {"a":{}}
hooked holder: [hook][hook]ok
  {"a":{},"h":{"x":1}}
magic holder: [get x][get x]ok
  {"a":{},"m":{"y":1}}
array holder: Error: Attempt to assign property "x" on array
  {"a":{"list":[]}}
string holder: Error: Attempt to assign property "x" on string
  {"a":{"s":"str"}}
