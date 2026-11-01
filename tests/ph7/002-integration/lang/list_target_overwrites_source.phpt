--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A destructuring target that overwrites its source does not change the later entries
--FILE--
<?php
$a = [1, 2];
$name = 'a';
[$$name, $b] = $a;
var_dump($a, $b);

$a = [1, 2];
[$b, ${'a'}] = $a;
var_dump($a, $b);

$a = [10, 20];
list($$name, $b) = $a;
var_dump($a, $b);

$o = new stdClass;
$o->p = [1, 2];
[$o->p, $b] = $o->p;
var_dump($o->p, $b);

$a = [['x' => 1], 2];
[$$name, $b] = $a;
var_dump($a, $b);

// A reference entry still binds into the source itself.
$a = [1, 2];
[&$first, $second] = $a;
$first = 'changed';
var_dump($a[0], $second);
--EXPECT--
int(1)
int(2)
int(2)
int(1)
int(10)
int(20)
int(1)
int(2)
array(1) {
  ["x"]=>
  int(1)
}
int(2)
string(7) "changed"
int(2)
