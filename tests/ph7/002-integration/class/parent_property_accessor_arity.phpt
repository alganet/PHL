--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
parent::$x::get() and set() on a property without hooks take an exact argument count
--FILE--
<?php
class Base {
    public int $count = 0;
}
class Extra extends Base {
    public int $count {
        set { parent::$count::set($value, "extra"); }
        get => parent::$count::get("extra");
    }
}
class Missing extends Base {
    public int $count {
        set { parent::$count::set(); }
    }
}
class Plain extends Base {
    public int $count {
        set { parent::$count::set($value * 2); }
        get => parent::$count::get();
    }
}

foreach ([new Extra(), new Missing(), new Plain()] as $object) {
    try {
        $object->count = 5;
        echo get_class($object), " stored\n";
    } catch (Error $e) {
        echo get_class($object), ": ", get_class($e), ": ", $e->getMessage(), "\n";
    }
    try {
        var_dump($object->count);
    } catch (Error $e) {
        echo get_class($object), ": ", get_class($e), ": ", $e->getMessage(), "\n";
    }
}
--EXPECT--
Extra: ArgumentCountError: Base::$count::set() expects exactly 1 argument, 2 given
Extra: ArgumentCountError: Base::$count::get() expects exactly 0 arguments, 1 given
Missing: ArgumentCountError: Base::$count::set() expects exactly 1 argument, 0 given
Missing: Error: Typed property Missing::$count must not be accessed before initialization
Plain stored
int(10)
