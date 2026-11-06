--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An enum is not cloneable to Reflection
--FILE--
<?php
enum Status { case Draft; }
enum Code: int { case Ok = 200; }
foreach ([Status::class, Code::class] as $enum) {
    var_dump((new ReflectionClass($enum))->isCloneable(), (new ReflectionEnum($enum))->isCloneable());
}
try {
    clone Status::Draft;
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
?>
--EXPECT--
bool(false)
bool(false)
bool(false)
bool(false)
Trying to clone an uncloneable object of class Status
