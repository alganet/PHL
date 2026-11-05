--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A serialized BcMath\Number with an empty value is refused
--FILE--
<?php
// A serialized BcMath\Number needs a non-empty string value; "" is no number.
$payloads = [
    'O:13:"BcMath\Number":1:{s:5:"value";s:0:"";}',
    'O:13:"BcMath\Number":1:{s:5:"value";s:3:"7.0";}',
    'O:13:"BcMath\Number":1:{s:5:"value";s:1:".";}',
    'O:13:"BcMath\Number":1:{s:5:"value";i:7;}',
    'O:13:"BcMath\Number":0:{}',
];
foreach ($payloads as $p) {
    try {
        $n = unserialize($p);
        echo "accepted: ", $n, " (scale ", $n->scale, ")\n";
    } catch (Exception $e) {
        echo $e->getMessage(), "\n";
    }
}
--EXPECT--
Invalid serialization data for BcMath\Number object
accepted: 7.0 (scale 1)
accepted: 0 (scale 0)
Invalid serialization data for BcMath\Number object
Invalid serialization data for BcMath\Number object
