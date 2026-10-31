--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The fully qualified __COMPILER_HALT_OFFSET__ is the halt offset too
--FILE--
<?php
namespace Foo;

var_dump(__COMPILER_HALT_OFFSET__ === \__COMPILER_HALT_OFFSET__, is_int(\__COMPILER_HALT_OFFSET__));
try {
    echo namespace\__COMPILER_HALT_OFFSET__;
} catch (\Error $e) {
    echo $e->getMessage(), "\n";
}
__halt_compiler();
--EXPECT--
bool(true)
bool(true)
Undefined constant "Foo\__COMPILER_HALT_OFFSET__"
