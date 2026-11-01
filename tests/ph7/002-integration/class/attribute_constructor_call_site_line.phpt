--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute constructor's argument errors name the attribute's line
--FILE--
<?php
#[Attribute]
class Limit {
    public function __construct(public int $max) {}
}

#[Limit]
function missing() {}

#[Limit("lots")]
function wrong() {}

foreach (['missing', 'wrong'] as $name) {
    $attribute = (new ReflectionFunction($name))->getAttributes()[0];
    try {
        $attribute->newInstance();
    } catch (TypeError $e) {
        echo get_class($e), ": ", str_replace(__FILE__, "FILE", $e->getMessage()), "\n";
    }
}
--EXPECT--
ArgumentCountError: Too few arguments to function Limit::__construct(), 0 passed in FILE on line 7 and exactly 1 expected
TypeError: Limit::__construct(): Argument #1 ($max) must be of type int, string given, called in FILE on line 10
