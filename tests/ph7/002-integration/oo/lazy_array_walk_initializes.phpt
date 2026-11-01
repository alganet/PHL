--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_walk() initializes a lazy object and walks its real properties
--FILE--
<?php
class C {
    public int $a = 1;
    public array $list = [1, [2]];
}
$rc = new ReflectionClass(C::class);
$walk = function (&$value, $key) {
    echo "$key\n";
    if ($key === 'a') {
        try {
            $value = 'string';
        } catch (TypeError $e) {
            echo $e->getMessage(), "\n";
        }
        $value = 2;
    }
};
$ghost = $rc->newLazyGhost(function ($o) { echo "ghost init\n"; });
array_walk($ghost, $walk);
var_dump($ghost->a);
$proxy = $rc->newLazyProxy(function () { echo "proxy init\n"; return new C; });
array_walk($proxy, $walk);
var_dump($proxy->a);
$deep = $rc->newLazyProxy(function () { echo "deep init\n"; return new C; });
array_walk_recursive($deep, function ($v, $k) { echo "leaf $k\n"; });
$failing = $rc->newLazyGhost(function ($o) { throw new RuntimeException('no init'); });
try {
    array_walk($failing, $walk);
} catch (RuntimeException $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}
var_dump($rc->isUninitializedLazyObject($failing));
--EXPECT--
ghost init
a
Cannot assign string to reference held by property C::$a of type int
list
int(2)
proxy init
a
Cannot assign string to reference held by property C::$a of type int
list
int(2)
deep init
leaf a
leaf 0
leaf 0
RuntimeException: no init
bool(true)
