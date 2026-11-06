--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionFunction takes a Stringable object as the function name
--FILE--
<?php
// ReflectionFunction takes a Stringable object as the function NAME it spells.
class Named {
    public function __construct(private string $name) {}
    public function __toString(): string { return $this->name; }
}
function local_helper(int $x): int { return $x; }
foreach (['strlen', 'local_helper', 'no_such_function'] as $name) {
    try {
        $r = new ReflectionFunction(new Named($name));
        echo $r->getName(), ' ', $r->getNumberOfParameters(), ' ', var_export($r->isInternal(), true), "\n";
    } catch (ReflectionException $e) {
        echo $e->getMessage(), "\n";
    }
}
--EXPECT--
strlen 1 true
local_helper 1 false
Function no_such_function() does not exist
