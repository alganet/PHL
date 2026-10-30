--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
#[\DelayedTargetValidation] moves internal attributes' target rules to newInstance()
--FILE--
<?php
#[DelayedTargetValidation]
#[NoDiscard]                 // a function attribute on a class: no effect, no error yet
class OnClass {}
#[DelayedTargetValidation]
#[Attribute]                 // the class-kind rule waits too
interface OnInterface {}
class Props {
    #[DelayedTargetValidation]
    #[Override]
    const C = 1;
    #[DelayedTargetValidation]
    #[SensitiveParameter]
    public $p = 2;
}
echo "compiled\n";
$tries = [
    (new ReflectionClass('OnClass'))->getAttributes()[1],
    (new ReflectionClass('OnInterface'))->getAttributes()[1],
    (new ReflectionClassConstant('Props', 'C'))->getAttributes()[1],
    (new ReflectionProperty('Props', 'p'))->getAttributes()[1],
    (new ReflectionClass('OnClass'))->getAttributes()[0],
];
foreach ($tries as $attr) {
    try {
        echo get_class($attr->newInstance()), "\n";
    } catch (Error $e) {
        echo $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
compiled
Attribute "NoDiscard" cannot target class (allowed targets: function, method)
Cannot apply #[\Attribute] to interface OnInterface
Attribute "Override" cannot target class constant (allowed targets: method, property)
Attribute "SensitiveParameter" cannot target property (allowed targets: parameter)
DelayedTargetValidation
