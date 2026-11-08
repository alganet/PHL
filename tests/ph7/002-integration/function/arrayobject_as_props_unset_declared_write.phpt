--TEST--
With ARRAY_AS_PROPS a write to a declared property the ArrayObject unset() goes to the storage
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
class C extends ArrayObject { public $p = 'own'; }
$c = new C(['p' => 'el'], ArrayObject::ARRAY_AS_PROPS);
unset($c->p);
$c->p = 'w';
var_dump($c['p'], array_key_exists('p', get_object_vars($c)));
$c->p .= '+';
var_dump($c['p']);
$d = new C([], 0);
unset($d->p);
$d->p = 'x';
var_dump(count($d), $d->p);
$ao = new ArrayObject(['p' => 1, 'q' => 2], ArrayObject::ARRAY_AS_PROPS);
unset($ao->p);
var_dump(count($ao));
class C2 extends ArrayObject { public $p = 'own'; }
$c = new C2(['p' => 'el'], ArrayObject::ARRAY_AS_PROPS);
unset($c->p);
var_dump($c->p, count($c));
unset($c->p);
var_dump(count($c), isset($c->p));
--EXPECT--
string(1) "w"
bool(false)
string(2) "w+"
int(0)
string(1) "x"
int(1)
string(2) "el"
int(1)
int(0)
bool(false)
