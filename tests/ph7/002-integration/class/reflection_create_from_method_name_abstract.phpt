--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
createFromMethodName() on an abstract ReflectionMethod subclass cannot instantiate it
--FILE--
<?php
class Target {
    public function act() {}
}
abstract class AbstractMethod extends ReflectionMethod {}
try {
    AbstractMethod::createFromMethodName('Target::act');
} catch (Error $e) {
    echo get_class($e), ': ', $e->getMessage(), "\n";
}
echo ReflectionMethod::createFromMethodName('Target::act')->name, "\n";
?>
--EXPECT--
Error: Cannot instantiate abstract class AbstractMethod
act
