--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
iterable beside Traversable is a duplicate type, by the resolved name
--DESCRIPTION--
The class half of `iterable` is \Traversable, matched by the name php resolved:
here an import alias inside a namespace, where a bare `Traversable` would be
the namespace's own class. php names the class as the import spells it.
--FILE--
<?php
namespace N;
use Traversable as T;
function f(T|iterable $x) {}
echo "unreached\n";
?>
--EXPECTF--
%ADuplicate type Traversable is redundant in %s on line 4%A
