--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property is backed only by $this->name in its hook's own body, not in a nested function
--FILE--
<?php
class Shapes {
    public $own { get => $this->own; }
    public $arrow { get => fn () => $this->arrow; }
    public $closure { get => function () { return $this->closure; }; }
    public $anonymous { get => new class { public $anonymous; function read() { return $this->anonymous; } }; }
    public $mixed { get => [fn () => $this->mixed, $this->mixed]; }
}
foreach ((new ReflectionClass(Shapes::class))->getProperties() as $property) {
    printf("%s: %s\n", $property->getName(), $property->isVirtual() ? "virtual" : "backed");
}
--EXPECT--
own: backed
arrow: virtual
closure: virtual
anonymous: virtual
mixed: backed
