--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parent hook call over a plain property takes only $value by name and shows its frame when it refuses
--INI--
zend.exception_ignore_args=0
zend.exception_string_param_max_len=15
--FILE--
<?php

class A {
    public mixed $prop1;
    public mixed $prop2 {
        set(mixed $custom) => $custom;
    }
}

class B extends A {
    public mixed $prop1 {
        set {
            parent::$prop1::set(value: 42);
            parent::$prop1::set(unknown: 43);
        }
    }
    public mixed $prop2 {
        set {
            parent::$prop2::set(custom: 42);
            parent::$prop2::set(value: 43);
        }
    }
}

$b = new B();

try {
    $b->prop1 = 0;
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
var_dump($b->prop1);

try {
    $b->prop2 = 0;
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
var_dump($b->prop2);


class PA { public int $p = 1; }
class PB extends PA {
    public int $p {
        get {
            try { return parent::$p::get(1); } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n", $e->getTraceAsString(), "\n"; return 0; }
        }
        set {
            try { parent::$p::set("x"); } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n", $e->getTraceAsString(), "\n"; }
        }
    }
}
$b = new PB;
var_dump($b->p);
$b->p = 3;
--EXPECTF--
Unknown named parameter $unknown
int(42)
Unknown named parameter $value
int(42)
ArgumentCountError: PA::$p::get() expects exactly 0 arguments, 1 given
#0 %s(46): PA->$p::get(1)
#1 %s(54): PB->$p::get()
#2 {main}
int(0)
TypeError: Cannot assign string to property PB::$p of type int
#0 %s(49): PA->$p::set('x')
#1 %s(55): PB->$p::set(3)
#2 {main}
