--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A store into an array element that references a typed property enforces its type
--FILE--
<?php
class T { public int $i = 0; }
$o = new T; $a = [];
$a[0] = &$o->i;
try { $a[0] = "abc"; } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
var_dump($a[0] = "7", $o->i);
$a['k']['j'] = &$o->i;
try { $a['k']['j'] = []; } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
var_dump($o);

class T2 { public ?string $p; public int $i = 0; }
$o = new T2;
$ref = &$o->p;
var_dump($ref = 0);
$x = ($ref = 1); var_dump($x);
var_dump($o->p = 2);
var_dump($o->i = "3");
$a = [];
$a[0] = &$o->p;
var_dump($a[0] = 4);
$r2 = &$o->i;
var_dump($r2 = "5", $r2 .= "6", $r2 += 1.0);

--EXPECT--
Cannot assign string to reference held by property T::$i of type int
int(7)
int(7)
Cannot assign array to reference held by property T::$i of type int
object(T)#1 (1) {
  ["i"]=>
  &int(7)
}
string(1) "0"
string(1) "1"
string(1) "2"
int(3)
string(1) "4"
int(5)
int(56)
int(57)
