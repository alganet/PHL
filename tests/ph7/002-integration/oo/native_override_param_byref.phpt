--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An override must take each parameter of a native parent the same way
--DESCRIPTION--
By-reference-ness must MATCH, whether the parent is compiled or native.
--FILE--
<?php
class NopObj extends ArrayObject { public function exchangeArray(&$array): array { return []; } }
echo "unreachable\n";
?>
--EXPECTF--
%ADeclaration of NopObj::exchangeArray(&$array): array must be compatible with ArrayObject::exchangeArray(object|array $array): array%A
