--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The shutdown symbol-table pass leaves a global that was ever a reference to the object store pass
--FILE--
<?php
class T {
    function __construct(public int $n) {}
    function __destruct() {
        global $g;
        echo "D{$this->n} g=", is_object($g) ? "T{$g->n}" : gettype($g), "\n";
    }
}
function nameIt() { global $g; }
function bindRef() { global $k; $r = &$k; }

// A global a function once named with `global` stays a reference in php: the
// shutdown walk over the symbol table passes it by, and the object store pass
// destructs it later, in creation order.
$g = new T(1);
$h = new T(2);
$k = new T(3);
$m = new T(4);
nameIt();
bindRef();
$a = new T(5);
$b = &$a;
unset($b);
echo "end\n";

--EXPECT--
end
D4 g=T1
D2 g=T1
D1 g=T1
D3 g=T1
D5 g=T1
