--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Attributes on a property or class constant list apply to every member
--DESCRIPTION--
`#[A] public $p, $q;` and `#[A] const X = 1, Y = 2;` give A to each member of
the list, not only the first. The arguments are compiled once, as the first
member's (__PROPERTY__ reads "p" for $q too), but evaluated per member, so an
object argument is a fresh instance each time. The doc comment stays with the
first member.
--FILE--
<?php
#[Attribute(Attribute::TARGET_ALL)]
class A { function __construct(public $v = null) {} }
class C {
    #[A(__PROPERTY__)] #[A(new stdClass)]
    public static $p, $q = 2, $r;
    /** doc */ #[A(1)] public int $t = 1, $u = 2;
    #[A(self::class)] const X = 1, Y = 2;
}
interface I { #[A] const K = 1, L = 2; }
foreach (['p', 'q', 'r', 't', 'u'] as $n) {
    $rp = new ReflectionProperty('C', $n);
    $a = $rp->getAttributes();
    echo $n, ' ', count($a), ' ', json_encode($a[0]->getArguments()), ' ', var_export($rp->getDocComment(), true), "\n";
}
$o1 = (new ReflectionProperty('C', 'p'))->getAttributes()[1]->getArguments()[0];
$o2 = (new ReflectionProperty('C', 'q'))->getAttributes()[1]->getArguments()[0];
var_dump($o1 == $o2, $o1 === $o2);
foreach ([['C', 'X'], ['C', 'Y'], ['I', 'K'], ['I', 'L']] as [$c, $n]) {
    $a = (new ReflectionClassConstant($c, $n))->getAttributes();
    echo $c, '::', $n, ' ', count($a), ' ', json_encode($a[0]->getArguments()), "\n";
}
--EXPECT--
p 2 ["p"] false
q 2 ["p"] false
r 2 ["p"] false
t 1 [1] '/** doc */'
u 1 [1] false
bool(true)
bool(false)
C::X 1 ["C"]
C::Y 1 ["C"]
I::K 1 []
I::L 1 []
