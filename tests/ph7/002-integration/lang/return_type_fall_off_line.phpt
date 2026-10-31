--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A typed function that falls off its end is refused at its closing brace
--FILE--
<?php
function arr(): array {
    if (false) {
        return [];
    }
}
function nev(): never {
    if (false) {
        throw new Exception('bad');
    }
}
$closure = function (): int {
};
class C {
    function m(): string {
    }
}
foreach (['arr', 'nev', $closure, [new C, 'm']] as $f) {
    try {
        $f();
    } catch (TypeError $e) {
        echo explode('(): ', $e->getMessage())[1], ' on line ', $e->getLine(), "\n";
    }
}
?>
--EXPECT--
Return value must be of type array, none returned on line 6
never-returning function must not implicitly return on line 11
Return value must be of type int, none returned on line 13
Return value must be of type string, none returned on line 16
