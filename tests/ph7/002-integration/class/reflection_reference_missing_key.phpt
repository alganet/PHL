--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionReference::fromArrayElement() refuses a key the array does not have
--FILE--
<?php
$value = 1;
$list = ['plain' => 1, 'bound' => &$value, 7 => 'seven'];
foreach (['plain', 'bound', 7, 'missing', 8] as $key) {
    try {
        $ref = ReflectionReference::fromArrayElement($list, $key);
        echo var_export($key, true), ': ', $ref === null ? 'null' : get_class($ref), "\n";
    } catch (ReflectionException $e) {
        echo var_export($key, true), ': ', $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
'plain': null
'bound': ReflectionReference
7: null
'missing': Array key not found
8: Array key not found
