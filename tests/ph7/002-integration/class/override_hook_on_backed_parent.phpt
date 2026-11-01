--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A hook's #[\Override] matches a backed parent property's implicit hook
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Stored {
    public $value { set { $this->value = $value * 2; } }
    public $plain;
    public $computed { get => 42; }
}
class Child extends Stored {
    public $value {
        #[\Override]
        get => parent::$value::get();
    }
    public $plain {
        #[\Override]
        set { $this->plain = strtoupper($value); }
    }
}
$child = new Child();
$child->value = 5;
$child->plain = "text";
var_dump($child->value, $child->plain);

eval('class Broken extends Stored {
    public $computed {
        #[\\Override]
        set { }
    }
}');
--EXPECTF--
int(10)
string(4) "TEXT"

Fatal error: Broken::$computed::set() has #[\Override] attribute, but no matching parent method exists in %s(22) : eval()'d code on line 4
Stack trace:
#0 {main}
