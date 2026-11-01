--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A delayed #[\NoDiscard] on a property hook is refused by newInstance()
--FILE--
<?php
class Box {
    public int $size {
        #[DelayedTargetValidation]
        #[NoDiscard]
        get => $this->size;
    }
    #[NoDiscard]
    public function measure(): int { return 1; }
}
$hook = (new ReflectionProperty(Box::class, 'size'))->getHook(PropertyHookType::Get);
try {
    $hook->getAttributes()[1]->newInstance();
} catch (Error $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}
$method = new ReflectionMethod(Box::class, 'measure');
var_dump(get_class($method->getAttributes()[0]->newInstance()));
--EXPECT--
Error: #[\NoDiscard] is not supported for property hooks
string(9) "NoDiscard"
