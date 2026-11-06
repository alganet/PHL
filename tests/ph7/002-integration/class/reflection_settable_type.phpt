--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionProperty::getSettableType() follows the set hook, and a get-only virtual property takes never
--FILE--
<?php
class Shapes {
    public $untyped;
    public int $typed;
    public int $readOnlyVirtual { get => 42; }
    public $untypedVirtual { get => 1; }
    public int $wideningVirtual { get => 1; set(int|string $value) {} }
    public int $backed { get => $this->backed; set => $value; }
    public ?int $wideningBacked { get => $this->wideningBacked; set(int|string|null $value) => (int) $value; }
    public int $getOnlyBacked { get => $this->getOnlyBacked; }
}
foreach ((new ReflectionClass(Shapes::class))->getProperties() as $p) {
    $type = $p->getSettableType();
    printf("%-16s %s\n", $p->getName(), $type === null ? 'NULL' : $type);
}
?>
--EXPECT--
untyped          NULL
typed            int
readOnlyVirtual  never
untypedVirtual   never
wideningVirtual  string|int
backed           int
wideningBacked   string|int|null
getOnlyBacked    int
