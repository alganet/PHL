--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
++ and -- refuse to take an int-typed property past the int range, naming a reference when the property is one
--FILE--
<?php
class C { public int $i = PHP_INT_MAX; public ?int $n = PHP_INT_MIN; public int|float $f = PHP_INT_MAX; public mixed $m = PHP_INT_MAX;
          public static int $s = PHP_INT_MAX; public int $j = 1; public $u; }
function t(string $what, callable $f) {
    try { $f(); echo "$what ok\n"; } catch (Error $e) { echo "$what ", get_class($e), ": ", $e->getMessage(), "\n"; }
}
$c = new C;
// an int-typed property refuses to leave the int range, and keeps its value
t('$c->i++', function () use ($c) { $c->i++; });
t('++$c->i', function () use ($c) { ++$c->i; });
t('$c->n--', function () use ($c) { $c->n--; });
t('C::$s++', function () { C::$s++; });
// a type with float in it takes the float
t('$c->f++', function () use ($c) { $c->f++; });
t('$c->m++', function () use ($c) { $c->m++; });
var_dump($c->i, $c->n, $c->f, $c->m, C::$s);

// through a reference the sentence names the property holding it
$r = &$c->i;
t('$r++', function () use (&$r) { $r++; });
t('$r .= "x"', function () use (&$r) { $r .= "x"; });
// ...and php's property stays a reference after the other holder goes
unset($r);
t('$c->i .= "x"', function () use ($c) { $c->i .= "x"; });
t('$c->i++', function () use ($c) { $c->i++; });
// a property bound to another
$c->u = &$c->j;
$c->j = PHP_INT_MAX;
t('$c->u++', function () use ($c) { $c->u++; });
t('$c->u .= "x"', function () use ($c) { $c->u .= "x"; });
var_dump($c->i, $c->j);

--EXPECT--
$c->i++ TypeError: Cannot increment property C::$i of type int past its maximal value
++$c->i TypeError: Cannot increment property C::$i of type int past its maximal value
$c->n-- TypeError: Cannot decrement property C::$n of type ?int past its minimal value
C::$s++ TypeError: Cannot increment property C::$s of type int past its maximal value
$c->f++ ok
$c->m++ ok
int(9223372036854775807)
int(-9223372036854775808)
float(9.223372036854776E+18)
float(9.223372036854776E+18)
int(9223372036854775807)
$r++ TypeError: Cannot increment a reference held by property C::$i of type int past its maximal value
$r .= "x" TypeError: Cannot assign string to reference held by property C::$i of type int
$c->i .= "x" TypeError: Cannot assign string to reference held by property C::$i of type int
$c->i++ TypeError: Cannot increment a reference held by property C::$i of type int past its maximal value
$c->u++ TypeError: Cannot increment a reference held by property C::$j of type int past its maximal value
$c->u .= "x" TypeError: Cannot assign string to reference held by property C::$j of type int
int(9223372036854775807)
int(9223372036854775807)
