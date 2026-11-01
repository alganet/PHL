--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait alias that makes a private method final draws php's compile warning
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
trait Helpers {
    private function secret() { return "secret"; }
    public function open() { return "open"; }
}

class Uses {
    use Helpers {
        secret as final;
        secret as final hidden;
        open as private final;
    }
}

$method = new ReflectionMethod(Uses::class, 'secret');
var_dump($method->isFinal(), $method->isPrivate());
--EXPECTF--

Warning: Private methods cannot be final as they are never overridden by other classes in %s on line 7

Warning: Private methods cannot be final as they are never overridden by other classes in %s on line 7
bool(true)
bool(true)
