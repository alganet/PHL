--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class whose interface is being autoloaded is not autoloaded itself
--FILE--
<?php
spl_autoload_register(function ($class) {
    echo "load $class\n";
    var_dump(class_exists('Widget'), interface_exists('Shape'));
    try {
        new ReflectionClass('Widget');
    } catch (ReflectionException $e) {
        echo $e->getMessage(), "\n";
    }
    if ($class === 'Shape') {
        eval('interface Shape {}');
    }
});
class Widget implements Shape {}
var_dump(class_exists('Widget'), new Widget instanceof Shape);
try {
    class Gadget implements Missing {}
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
--EXPECT--
load Shape
bool(false)
bool(false)
Class "Widget" does not exist
bool(true)
bool(true)
load Missing
bool(true)
bool(true)
Interface "Missing" not found
