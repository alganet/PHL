--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The base chain of a subscripted ?? operand is read silently
--INI--
error_reporting=-1
--FILE--
<?php
// The base chain of a subscripted `??` operand is read in isset-mode link by
// link: a null or missing property on the way to `['k']` says nothing. An
// expression INSIDE the brackets is an ordinary read and still warns.
class C { public $col = null; public $arr = []; public $obj; function __construct() { $this->obj = new stdClass; } }
$c = new C; $n = null; $o = new stdClass;
var_dump($c->col->options['values'] ?? 'd1');
var_dump($c->missing->x['k'] ?? 'd2');
var_dump($n->a['b'] ?? 'd3');
var_dump($c->obj->p['k'] ?? 'd4');
var_dump($c->arr['k']->p ?? 'd5');
var_dump($n['a']->b['c'] ?? 'd6');
var_dump($o->q[$o->r] ?? 'd7');
var_dump(isset($c->col->options['values']));
--EXPECTF--
string(2) "d1"
string(2) "d2"
string(2) "d3"
string(2) "d4"
string(2) "d5"
string(2) "d6"
PHP Warning:  Undefined property: stdClass::$r in %s on line 13
string(2) "d7"
bool(false)
