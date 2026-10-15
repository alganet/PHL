--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
parent::$x::get()/set() is a parent hook call in any keyword case
--DESCRIPTION--
`parent` is a keyword and folds like one: `PARENT::$x::Get()` calls the
parent's hook exactly as the lowercase spelling does.
--FILE--
<?php
class P { public int $x = 1 { get => $this->x * 10; set { $this->x = $value + 1; } } }
class C extends P {
    public int $x {
        get => PARENT::$x::Get() + 1;
        set { Parent::$x::SET($value * 2); }
    }
}
$c = new C;
$c->x = 3;
var_dump($c->x);
$o = new class { public $z { get => PARENT::$z::GET(); } };
try { var_dump($o->z); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
--EXPECT--
int(71)
Error: Cannot use "parent" when current class scope has no parent
