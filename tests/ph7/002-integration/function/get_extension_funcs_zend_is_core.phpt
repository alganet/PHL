--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
get_extension_funcs() takes "zend" in any case as the Core extension
--FILE--
<?php
foreach (["zend", "Zend", "ZEND", "zend\0tail"] as $name) {
    $funcs = get_extension_funcs($name);
    var_dump($funcs === get_extension_funcs("Core"), in_array("strlen", $funcs, true));
}
foreach (["zen", "zendx", "zend_"] as $name) {
    var_dump(get_extension_funcs($name));
}
?>
--EXPECT--
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
bool(false)
bool(false)
bool(false)
