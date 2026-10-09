--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A method implementing a native interface may not demand an argument its caller never passes
--DESCRIPTION--
Countable::count() takes nothing, so an implementation requiring $mode is
unreachable from every count() call. php refuses the declaration; a native
parent's parameters were never judged here, so it compiled.
--FILE--
<?php
class NopCount implements Countable { public function count($mode): int { return 0; } }
echo "unreachable\n";
?>
--EXPECTF--
%ADeclaration of NopCount::count($mode): int must be compatible with Countable::count(): int%A
