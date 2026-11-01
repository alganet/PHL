--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stored 'C::method' callback registered from an instance keeps its $this
--FILE--
<?php
class T {
    function reg() {
        register_shutdown_function('T::m');
        register_shutdown_function([self::class, 'm']);
        register_shutdown_function([T::class, 'm'], 5);
    }
    function m($x = 0) { echo "m: ", isset($this) ? get_class($this) : "none", " $x\n"; }
}
(new T)->reg();
echo "end\n";
--EXPECT--
end
m: T 0
m: T 0
m: T 5
