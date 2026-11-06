--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionMethod::createFromMethodName() called on a subclass answers that subclass
--FILE--
<?php
class Target {
    public function act() {}
}
class LoggedMethod extends ReflectionMethod {
    public function __construct($objectOrMethod, $method = null) {
        echo "subclass constructor ran\n";
        parent::__construct($objectOrMethod, $method);
    }
}
$m = LoggedMethod::createFromMethodName('Target::act');
echo get_class($m), ' ', $m->class, '::', $m->name, "\n";
$plain = ReflectionMethod::createFromMethodName('Target::act');
echo get_class($plain), "\n";
try {
    LoggedMethod::createFromMethodName('Target::missing');
} catch (ReflectionException $e) {
    echo $e->getMessage(), "\n";
}
?>
--EXPECT--
LoggedMethod Target::act
ReflectionMethod
Method Target::missing() does not exist
