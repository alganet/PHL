--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An override of a native variadic method must stay variadic
--DESCRIPTION--
ReflectionClass::newInstance(mixed ...$args) accepts any number of arguments;
an override with one fixed parameter does not.
--FILE--
<?php
class NopRefl extends ReflectionClass { public function newInstance($first): object { return $this; } }
echo "unreachable\n";
?>
--EXPECTF--
%ADeclaration of NopRefl::newInstance($first): object must be compatible with ReflectionClass::newInstance(mixed ...$args): object%A
