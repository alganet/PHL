--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unhandled whole-valued float is named of type float when match errors name types
--INI--
zend.exception_ignore_args=1
--FILE--
<?php
foreach ([2.0, -0.0, 0.0, 1e100, 1.5, 3, "s", null, true] as $v) {
    try {
        match ($v) {};
    } catch (\UnhandledMatchError $e) {
        echo $e->getMessage(), "\n";
    }
}
--EXPECT--
Unhandled match case of type float
Unhandled match case of type float
Unhandled match case of type float
Unhandled match case of type float
Unhandled match case of type float
Unhandled match case of type int
Unhandled match case of type string
Unhandled match case of type null
Unhandled match case of type bool
