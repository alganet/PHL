--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
self in an anonymous class's union type names the class in argument and return errors
--FILE--
<?php
class Base {}
$plain = new class {
    public function take(self|string $x) {}
    public function give(): self|int { return new stdClass; }
    public function again(): static|int { return "many"; }
};
$child = new class extends Base {
    public function take(self|array $x) {}
    public function up(parent|int $x) {}
};
foreach ([
    fn() => $plain->take(null),
    fn() => $plain->give(),
    fn() => $plain->again(),
    fn() => $child->take(null),
    fn() => $child->up(null),
] as $call) {
    try {
        $call();
    } catch (TypeError $e) {
        echo $e->getMessage(), "\n";
    }
}

interface Shape {}
$shape = new class implements Shape {
    public function a(): static|int { return "x"; }
    public function b(): ?static { return "x"; }
    public function c(): Shape|static|null { return "x"; }
};
foreach (['a', 'b', 'c'] as $m) {
    try {
        $shape->$m();
    } catch (TypeError $e) {
        echo $e->getMessage(), "\n";
    }
}
--EXPECTF--
class@anonymous(): Argument #1 ($x) must be of type class@anonymous|string, null given, called in %s on line 13
class@anonymous::give(): Return value must be of type class@anonymous|int, stdClass returned
class@anonymous::again(): Return value must be of type class@anonymous, string returned
Base@anonymous(): Argument #1 ($x) must be of type Base@anonymous|array, null given, called in %s on line 16
Base@anonymous(): Argument #1 ($x) must be of type Base|int, null given, called in %s on line 17
Shape@anonymous::a(): Return value must be of type Shape@anonymous, string returned
Shape@anonymous::b(): Return value must be of type ?Shape@anonymous, string returned
Shape@anonymous::c(): Return value must be of type Shape|Shape@anonymous, string returned
