--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-value get hook does not implement an abstract class's abstract &get hook
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
abstract class HasRef {
    abstract public $value { &get; }
}

class ByValue extends HasRef {
    public $value {
        get => 42;
    }
}

echo "not reached\n";
--EXPECTF--

Fatal error: Declaration of ByValue::$value::get() must be compatible with & HasRef::$value::get() in %s on line 8
Stack trace:
#0 {main}
