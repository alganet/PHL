--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An error handler that unsets the property a read-modify-write warned about
--FILE--
<?php
#[AllowDynamicProperties]
class C {
    public $a;
    public $n = 0;
    function unsetA() { $this->n++; unset($this->a); return true; }
}
$c = new C;
set_error_handler([$c, 'unsetA']);
unset($c->a);
$c->a += 5;
var_dump($c->a);
unset($c->a);
$c->a .= 'x';
var_dump($c->a);
unset($c->a);
$c->a++;
var_dump($c->a);
var_dump($c->n);
restore_error_handler();

$d = new C;
set_error_handler(function () use ($d) { unset($d->dyn); return true; });
$d->dyn -= 3;
var_dump($d->dyn);
?>
--EXPECT--
int(5)
string(1) "x"
int(1)
int(3)
int(-3)
