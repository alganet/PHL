--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An override may not widen a native parent's real return type
--DESCRIPTION--
A native method's real (not tentative) return type is covariant like any
other: widening it is the fatal, not the tentative-type deprecation.
--FILE--
<?php
class NopDate extends DateTime { public static function createFromInterface(DateTimeInterface $object): DateTimeInterface { return $object; } }
echo "unreachable\n";
?>
--EXPECTF--
%ADeclaration of NopDate::createFromInterface(DateTimeInterface $object): DateTimeInterface must be compatible with DateTime::createFromInterface(DateTimeInterface $object): DateTime%A
