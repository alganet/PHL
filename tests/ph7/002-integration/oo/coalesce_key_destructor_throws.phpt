--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ??= whose temporary key's destructor throws after offsetSet
--FILE--
<?php
class AA2 implements ArrayAccess {
    public function offsetExists($k): bool { return false; }
    public function offsetGet($k): mixed { return null; }
    public function offsetSet($k,$v): void { echo "set\n"; }
    public function offsetUnset($k): void {}
}
class Dtor { public function __destruct() { throw new Exception("dtor"); } }
$ary = ["foo" => new AA2];
try {
    $ary['foo'][new Dtor] ??= 'bar';
} catch (Exception $e) {
    echo $e->getMessage(), "\n";
}
echo "end\n";
--EXPECT--
set
dtor
end
