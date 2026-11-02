--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The parameters of a closure's __invoke over a builtin describe the builtin's own
--FILE--
<?php
function describe(ReflectionMethod $m) {
    return implode(', ', array_map(
        fn($p) => ($p->getType() ?? '-') . ' ' . ($p->isPassedByReference() ? '&' : '')
            . ($p->isVariadic() ? '...' : '') . '$' . $p->getName() . ($p->isOptional() ? ' = ?' : ''),
        $m->getParameters()));
}
foreach (['strlen', 'iterator_to_array', 'array_map', 'str_replace', 'array_walk'] as $fn) {
    echo $fn, ': ', describe(new ReflectionMethod(Closure::fromCallable($fn), '__invoke')), "\n";
}
echo 'strlen(...): ', describe(new ReflectionMethod(strlen(...), '__invoke')), "\n";
$p = (new ReflectionMethod(Closure::fromCallable('str_replace'), '__invoke'))->getParameters()[3];
var_dump($p->getPosition(), $p->getDeclaringFunction()->getName());
?>
--EXPECT--
strlen: string $string
iterator_to_array: Traversable|array $iterator, bool $preserve_keys = ?
array_map: ?callable $callback, array $array, array ...$arrays = ?
str_replace: array|string $search, array|string $replace, array|string $subject, - &$count = ?
array_walk: object|array &$array, callable $callback, mixed $arg = ?
strlen(...): string $string
int(3)
string(8) "__invoke"
