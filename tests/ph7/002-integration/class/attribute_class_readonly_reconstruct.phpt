--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute class constructor called twice meets its readonly property
--FILE--
<?php
foreach ([fn() => new Deprecated("foo"), fn() => new Deprecated(), fn() => new NoDiscard("foo"), fn() => new SensitiveParameterValue(1)] as $mk) {
    $o = $mk();
    try { $o->__construct("bar"); echo "reconstructed\n"; } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
    var_dump($o instanceof SensitiveParameterValue ? $o->getValue() : $o->message);
}
$a = new Attribute(1); $a->__construct(2); var_dump($a->flags);
--EXPECT--
Error: Cannot modify readonly property Deprecated::$message
string(3) "foo"
Error: Cannot modify readonly property Deprecated::$message
NULL
Error: Cannot modify readonly property NoDiscard::$message
string(3) "foo"
Error: Cannot modify readonly property SensitiveParameterValue::$value
int(1)
int(2)
