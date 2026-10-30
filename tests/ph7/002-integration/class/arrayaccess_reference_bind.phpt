--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Binding a reference into a user ArrayAccess fetches through offsetGet, then refuses
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "[$msg]\n"; return true; });
class ByValue implements ArrayAccess {
    function offsetGet($i): mixed { echo "offsetGet(", var_export($i, true), ")\n"; return 1; }
    function offsetSet($i, $v): void { echo "offsetSet\n"; }
    function offsetExists($i): bool { return true; }
    function offsetUnset($i): void {}
}
class ByRef implements ArrayAccess {
    private $d = [];
    function &offsetGet($i): mixed { echo "offsetGet\n"; return $this->d; }
    function offsetSet($i, $v): void {}
    function offsetExists($i): bool { return true; }
    function offsetUnset($i): void {}
}
class Throws implements ArrayAccess {
    function offsetGet($i): mixed { throw new LogicException('from offsetGet'); }
    function offsetSet($i, $v): void {}
    function offsetExists($i): bool { return true; }
    function offsetUnset($i): void {}
}
$x = 1;
foreach (['ByValue', '', 'ByRef', 'Throws'] as $class) {
    try {
        if ($class === '') {
            $o = new ByValue;
            $o[] =& $x;
        } else {
            $o = new $class;
            $o['k'] =& $x;
        }
        echo "bound\n";
    } catch (Throwable $e) {
        echo get_class($e), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
offsetGet('k')
[Indirect modification of overloaded element of ByValue has no effect]
Error: Cannot assign by reference to an array dimension of an object
offsetGet(NULL)
[Indirect modification of overloaded element of ByValue has no effect]
Error: Cannot assign by reference to an array dimension of an object
offsetGet
Error: Cannot assign by reference to an array dimension of an object
LogicException: from offsetGet
