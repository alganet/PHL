--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
net_get_interfaces() lists each interface with its unicast addresses and an up flag
--FILE--
<?php
// Which interfaces exist is the machine's; what holds everywhere is the shape:
// each interface has a "unicast" list and an "up" flag, every entry has its
// flags, and the IPv4 loopback is 127.0.0.1/255.0.0.0 with php's key order.
$ifaces = net_get_interfaces();
var_dump(is_array($ifaces) && count($ifaces) > 0);
$shape = true;
$loopback = null;
foreach ($ifaces as $name => $iface) {
    if (!is_string($name) || !is_array($iface['unicast'] ?? null) || !is_bool($iface['up'] ?? null)) {
        $shape = false;
    }
    foreach ($iface['unicast'] as $entry) {
        if (!is_int($entry['flags'] ?? null)) {
            $shape = false;
        }
        if (($entry['address'] ?? null) === '127.0.0.1') {
            $loopback = $entry;
        }
    }
}
var_dump($shape);
echo implode(',', array_keys($loopback)), "\n";
var_dump($loopback['family'], $loopback['netmask']);
echo new ReflectionFunction('net_get_interfaces');
--EXPECT--
bool(true)
bool(true)
flags,family,address,netmask
int(2)
string(9) "255.0.0.0"
Function [ <internal:standard> function net_get_interfaces ] {

  - Parameters [0] {
  }
  - Return [ array|false ]
}
