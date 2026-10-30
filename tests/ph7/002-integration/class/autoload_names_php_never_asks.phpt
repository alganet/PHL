--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The autoloader is never asked for an invalid class name, nor again for one in progress
--FILE--
<?php
spl_autoload_register(function ($name) {
    echo "autoload($name)\n";
    var_dump(class_exists(strtoupper($name)));   // the same class in another case: not asked again
});
var_dump(class_exists('SomeClass'));
foreach (['../BUG', 'a b', 'x-y', 'Ok\Name_1'] as $name) {
    try { new $name; } catch (Error $e) { echo $e->getMessage(), "\n"; }
}
?>
--EXPECT--
autoload(SomeClass)
bool(false)
bool(false)
Class "../BUG" not found
Class "a b" not found
Class "x-y" not found
autoload(Ok\Name_1)
bool(false)
Class "Ok\Name_1" not found
