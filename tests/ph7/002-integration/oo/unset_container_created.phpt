--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The object an unset() reaches through is created when missing, silently
--DESCRIPTION--
php fetches the containers of `unset($o->a->b->c)` -- and of
`unset($o->a->b['k'])` and `unset($o->a->arr['x']->p)` -- with its UNSET fetch: a
missing property on the way is created null without a warning, and a null,
string or int container answers null silently, so the unset does nothing and
says nothing. This engine read the containers, warning "Undefined property" and
"Attempt to read property ... on null" and creating nothing.
--FILE--
<?php
/* php fetches the object an unset() reaches through with its UNSET fetch: a
 * missing property on the way is created null, silently, and a non-object there
 * answers null without a word -- there is nothing to unset, and nothing is said. */
function t($label, $f) { echo "$label: "; $q = new stdClass; $q->a = new stdClass; try { $f($q); echo "ok\n"; } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } echo "  ", json_encode($q), "\n"; }
set_error_handler(function ($no, $msg) { echo "[warning: $msg] "; return true; });
t('unset b->c', function ($q) { unset($q->a->b->c); });
t('unset x->y', function ($q) { unset($q->x->y); });
t('unset dim', function ($q) { unset($q->a->b['k']); });
t('unset deep', function ($q) { unset($q->a->b->c->d); });
t('unset dim then prop', function ($q) { unset($q->a->arr['x']->p); });
t('unset existing', function ($q) { $q->a->b = new stdClass; $q->a->b->c = 1; $q->a->b->d = 2; unset($q->a->b->c); });
t('unset existing dim', function ($q) { $q->a->arr = ['k' => 1, 'j' => 2]; unset($q->a->arr['k']); });
t('unset on string container', function ($q) { $q->a->s = 'str'; unset($q->a->s->x); });
t('unset on int container', function ($q) { $q->a->i = 5; unset($q->a->i->x); });
t('unset via undefined var', function ($q) { unset($undef->p->q); });
t('unset static container', function ($q) { unset(U::$o->p); });
t('unset magic', function ($q) { $m = new MU; unset($m->x->y); });
t('unset typed uninit', function ($q) { $t = new TU; unset($t->t->x); });
t('unset readonly holder', function ($q) { $r = new RU(new stdClass); $r->ro->x = 1; unset($r->ro->x); var_dump(isset($r->ro->x)); });
class U { public static $o; }
#[AllowDynamicProperties] class MU { function __get($n) { echo "[get $n]"; return null; } }
class TU { public stdClass $t; }
class RU { public function __construct(public readonly stdClass $ro) {} }
?>
--EXPECT--
unset b->c: ok
  {"a":{"b":null}}
unset x->y: ok
  {"a":{},"x":null}
unset dim: ok
  {"a":{"b":null}}
unset deep: ok
  {"a":{"b":null}}
unset dim then prop: ok
  {"a":{"arr":null}}
unset existing: ok
  {"a":{"b":{"d":2}}}
unset existing dim: ok
  {"a":{"arr":{"j":2}}}
unset on string container: ok
  {"a":{"s":"str"}}
unset on int container: ok
  {"a":{"i":5}}
unset via undefined var: [warning: Undefined variable $undef] ok
  {"a":{}}
unset static container: ok
  {"a":{}}
unset magic: [get x][warning: Indirect modification of overloaded property MU::$x has no effect] ok
  {"a":{}}
unset typed uninit: ok
  {"a":{}}
unset readonly holder: bool(false)
ok
  {"a":{}}
