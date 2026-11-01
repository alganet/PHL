--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
#[\DelayedTargetValidation] lets #[\NoDiscard] sit on a property hook
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Box {
    public int $n = 0 {
        #[\DelayedTargetValidation]
        #[\NoDiscard]
        get => $this->n * 2;
        #[\DelayedTargetValidation]
        #[\NoDiscard("never applies")]
        set => $value + 1;
    }
}
$b = new Box;
$b->n = 4;
$b->n;
echo $b->n, "\n";
$hook = (new ReflectionProperty(Box::class, 'n'))->getHook(PropertyHookType::Get);
foreach ($hook->getAttributes() as $a) {
    echo $a->getName(), "\n";
}

--EXPECTF--
10
DelayedTargetValidation
NoDiscard
