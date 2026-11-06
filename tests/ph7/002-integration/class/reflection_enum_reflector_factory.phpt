--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Reflection hands back a ReflectionEnum wherever the class it names is an enum
--FILE--
<?php
interface HasLabel { public function label(): string; }
enum Suit: string implements HasLabel {
    case Hearts = 'H';
    public function label(): string { return 'suit'; }
    public static function make(Suit $s = Suit::Hearts): self { return $s; }
}
class Holder { public Suit $suit; }

$m = new ReflectionMethod(Suit::class, 'label');
echo get_class($m->getDeclaringClass()), "\n";
echo get_class((new ReflectionClassConstant(Suit::class, 'Hearts'))->getDeclaringClass()), "\n";
echo get_class((new ReflectionEnumBackedCase(Suit::class, 'Hearts'))->getEnum()), "\n";
echo get_class((new ReflectionProperty(Holder::class, 'suit'))->getDeclaringClass()), "\n";
echo get_class((new ReflectionMethod(Suit::class, 'make'))->getParameters()[0]->getDeclaringClass()), "\n";
echo $m->getDeclaringClass()->getBackingType(), "\n";
?>
--EXPECT--
ReflectionEnum
ReflectionEnum
ReflectionEnum
ReflectionClass
ReflectionEnum
string
