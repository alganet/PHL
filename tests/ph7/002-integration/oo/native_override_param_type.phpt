--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An override may not narrow a native parent's parameter type
--DESCRIPTION--
ArrayIterator::offsetGet() takes mixed; an override taking only int breaks
every caller passing a string key. The parent's type is the signature
table's text, read into the same lattice a compiled parent's is.
--FILE--
<?php
class NopIter extends ArrayIterator { public function offsetGet(int $key): mixed { return null; } }
echo "unreachable\n";
?>
--EXPECTF--
%ADeclaration of NopIter::offsetGet(int $key): mixed must be compatible with ArrayIterator::offsetGet(mixed $key): mixed%A
