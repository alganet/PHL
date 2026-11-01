--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reference bound to a hooked property asks its get hook before the refusal
--FILE--
<?php
class ByRefGet {
    public $p = 0 {
        &get { echo "ByRefGet get\n"; return $this->p; }
    }
}
class PlainGet {
    public $p = 0 {
        get { echo "PlainGet get\n"; return $this->p; }
    }
}
class SetOnly {
    public $p = 0 {
        set($v) { echo "SetOnly set\n"; $this->p = $v; }
    }
}
class ThrowingGet {
    public $p = 0 {
        get { if ($this->p === 0) { throw new RuntimeException("get refused"); } return $this->p; }
    }
}
foreach (['ByRefGet', 'PlainGet', 'SetOnly', 'ThrowingGet'] as $class) {
    $object = new $class;
    try {
        $object->p = &$target;
        echo "$class bound\n";
    } catch (Throwable $e) {
        echo $class, ": ", get_class($e), ": ", $e->getMessage(), "\n";
    }
}
--EXPECT--
ByRefGet get
ByRefGet: Error: Cannot assign by reference to overloaded object
PlainGet get
PlainGet: Error: Cannot assign by reference to overloaded object
SetOnly: Error: Indirect modification of SetOnly::$p is not allowed
ThrowingGet: RuntimeException: get refused
