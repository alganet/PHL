--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
#[\NoDiscard] on __call and __callStatic warns naming the called method
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Clazz {
    #[\NoDiscard("use it")]
    public function __call(string $name, array $args): int { echo "__call($name)\n"; return 1; }
    #[\NoDiscard]
    public static function __callStatic(string $name, array $args): int { echo "__callStatic($name)\n"; return 2; }
}
class Child extends Clazz {}
$c = new Child;
$c->first();
Child::second();
(void)$c->third();
$x = $c->fourth();
echo $x + Clazz::fifth(), "\n";

--EXPECTF--

Warning: The return value of method Clazz::first() should either be used or intentionally ignored by casting it as (void), use it in %s on line 10
__call(first)

Warning: The return value of method Clazz::second() should either be used or intentionally ignored by casting it as (void) in %s on line 11
__callStatic(second)
__call(third)
__call(fourth)
__callStatic(fifth)
3
