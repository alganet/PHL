--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A loader its variance checks asked for may extend the class waiting on them
--FILE--
<?php
spl_autoload_register(function ($class) {
    echo "load $class\n";
    if ($class === 'Base') {
        class Base {
            public function make(): Base { return $this; }
            public function pair(): Base { return $this; }
        }
    } elseif ($class === 'Mid') {
        class Mid extends Base {
            public function make(): Leaf { return new Leaf; }
            public function pair(): Twin { return new Twin; }
        }
    } elseif ($class === 'Leaf') {
        class Leaf extends Mid {}
        echo "Leaf declared\n";
    } else {
        class Twin extends Mid {}
        echo "Twin declared\n";
    }
});
$m = new Mid;
var_dump(get_class($m->make()), get_class($m->pair()));
--EXPECT--
load Mid
load Base
load Leaf
load Twin
Twin declared
Leaf declared
string(4) "Leaf"
string(4) "Twin"
