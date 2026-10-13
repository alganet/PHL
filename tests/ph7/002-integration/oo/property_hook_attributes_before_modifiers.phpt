--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property hook takes its attributes before its modifiers
--FILE--
<?php
#[Attribute(Attribute::TARGET_ALL | Attribute::IS_REPEATABLE)] class Q { function __construct(public $n = 0) {} }
class K {
    public $x {
        #[Q(1)] final get => 1;
        #[Q(2)] #[Q(3)] set { }
    }
}
$p = new ReflectionProperty(K::class, 'x');
foreach ([PropertyHookType::Get, PropertyHookType::Set] as $t) {
    $h = $p->getHook($t);
    echo $t->name, " final=", var_export($h->isFinal(), true), " attrs=";
    foreach ($h->getAttributes() as $a) echo $a->newInstance()->n, " ";
    echo "\n";
}
echo (new K)->x, "\n";
?>
--EXPECT--
Get final=true attrs=1 
Set final=false attrs=2 3 
1
