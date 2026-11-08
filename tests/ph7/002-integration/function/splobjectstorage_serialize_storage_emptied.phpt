--TEST--
SplObjectStorage::serialize() writes the pair it copied when an element's __serialize() empties the storage
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
class C {
    function __serialize(): array {
        global $store;
        $store->removeAll($store);
        return [];
    }
}
$store = new SplObjectStorage;
$store[new C] = new stdClass;
var_dump($store->serialize(), count($store));
$store = new SplObjectStorage;
$a = new stdClass; $b = new stdClass;
$store[new C] = 'first';
$store[$a] = 'second';
$store[$b] = ['third'];
var_dump($store->serialize(), count($store));
--EXPECT--
string(47) "x:i:1;O:1:"C":0:{},O:8:"stdClass":0:{};m:a:0:{}"
int(0)
string(40) "x:i:3;O:1:"C":0:{},s:5:"first";;m:a:0:{}"
int(0)
