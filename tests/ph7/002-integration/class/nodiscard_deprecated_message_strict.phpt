--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A strict file's NoDiscard or Deprecated argument that is no string is refused from inside the constructor
--INI--
zend.exception_ignore_args=0
--FILE--
<?php
declare(strict_types=1);
#[\NoDiscard(5)] function g(): int { return 1; }
#[\Deprecated(since: 85)] function h() {}
#[\Deprecated([])] function k() {}
foreach (['g', 'h'] as $fn) {
    foreach ((new ReflectionFunction($fn))->getAttributes() as $a) {
        try { var_dump($a->newInstance()); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
    }
}
foreach (['g', 'h', 'k'] as $fn) {
    try { $fn(); } catch (TypeError $e) { echo $e->getMessage(), "\n", $e->getTraceAsString(), "\n"; }
}
--EXPECTF--
NoDiscard::__construct(): Argument #1 ($message) must be of type ?string, int given
Deprecated::__construct(): Argument #2 ($since) must be of type ?string, int given
NoDiscard::__construct(): Argument #1 ($message) must be of type ?string, int given
#0 %s(12): NoDiscard->__construct(5)
#1 {main}
Deprecated::__construct(): Argument #2 ($since) must be of type ?string, int given
#0 %s(12): Deprecated->__construct(NULL, 85)
#1 {main}
Deprecated::__construct(): Argument #1 ($message) must be of type ?string, array given
#0 %s(12): Deprecated->__construct(Array)
#1 {main}
