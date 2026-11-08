--TEST--
empty() on an SplFixedArray takes an overridden offsetExists() as the answer and never asks a user offsetGet()
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
class E extends SplFixedArray {
    public function offsetExists($n): bool { echo "E::offsetExists($n)\n"; return parent::offsetExists($n); }
    public function offsetGet($n): mixed { echo "E::offsetGet($n)\n"; return parent::offsetGet($n); }
}
class G extends SplFixedArray {
    public function offsetGet($n): mixed { echo "G::offsetGet($n)\n"; return parent::offsetGet($n); }
}
foreach ([new E(4), new G(4)] as $a) {
    echo "== ", get_class($a), "\n";
    $a[0] = 0; $a[1] = 'x'; $a[2] = null;
    foreach ([0, 1, 2, 3, 9] as $i) {
        echo "empty($i): "; var_dump(empty($a[$i]));
        echo "isset($i): "; var_dump(isset($a[$i]));
        echo "??($i): "; var_dump($a[$i] ?? 'dflt');
    }
}
--EXPECT--
== E
empty(0): E::offsetExists(0)
bool(false)
isset(0): E::offsetExists(0)
bool(true)
??(0): E::offsetExists(0)
E::offsetGet(0)
int(0)
empty(1): E::offsetExists(1)
bool(false)
isset(1): E::offsetExists(1)
bool(true)
??(1): E::offsetExists(1)
E::offsetGet(1)
string(1) "x"
empty(2): E::offsetExists(2)
bool(true)
isset(2): E::offsetExists(2)
bool(false)
??(2): E::offsetExists(2)
string(4) "dflt"
empty(3): E::offsetExists(3)
bool(true)
isset(3): E::offsetExists(3)
bool(false)
??(3): E::offsetExists(3)
string(4) "dflt"
empty(9): E::offsetExists(9)
bool(true)
isset(9): E::offsetExists(9)
bool(false)
??(9): E::offsetExists(9)
string(4) "dflt"
== G
empty(0): bool(true)
isset(0): bool(true)
??(0): G::offsetGet(0)
int(0)
empty(1): bool(false)
isset(1): bool(true)
??(1): G::offsetGet(1)
string(1) "x"
empty(2): bool(true)
isset(2): bool(false)
??(2): string(4) "dflt"
empty(3): bool(true)
isset(3): bool(false)
??(3): string(4) "dflt"
empty(9): bool(true)
isset(9): bool(false)
??(9): string(4) "dflt"
