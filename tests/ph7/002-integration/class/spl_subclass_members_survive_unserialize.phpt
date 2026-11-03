--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A subclass of an SPL container gets its protected and private properties back from unserialize()
--FILE--
<?php
/* The containers' payload carries the object's own properties under php's
 * mangled names ("\0*\0p" protected, "\0Class\0p" private); unserialize()
 * puts each back into the property it names. */
class Obj extends ArrayObject { protected $prot; private $priv; public $pub; }
class Store extends SplObjectStorage { protected $prot; }
class Lst extends SplDoublyLinkedList { protected $prot; }
class Heap extends SplMinHeap { protected $prot; }
class It extends ArrayIterator { private $priv; }
$reader = function () { return [$this->prot ?? null, $this->priv ?? null, $this->pub ?? null]; };
foreach ([new Obj([1]), new Store, new Lst, new Heap, new It([1])] as $o) {
    (function () {
        if (property_exists($this, 'prot')) { $this->prot = 'protected value'; }
        if (property_exists($this, 'priv')) { $this->priv = 'private value'; }
        if (property_exists($this, 'pub')) { $this->pub = 'public value'; }
    })->call($o);
    $back = unserialize(serialize($o));
    echo get_class($back), ": ", json_encode(Closure::bind($reader, $back, get_class($back))()), "\n";
}
--EXPECT--
Obj: ["protected value","private value","public value"]
Store: ["protected value",null,null]
Lst: ["protected value",null,null]
Heap: ["protected value",null,null]
It: [null,"private value",null]
