--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A hook marked #[\Override] needs a parent hook of its kind, or a parent property with none
--DESCRIPTION--
A parent property WITH hooks is overridden hook by hook: a set hook marked
#[\Override] over a parent that only hooks get has no matching parent method.
php judges the methods before the hooks.
--FILE--
<?php
class PhoP { public $x { get => 1; } }
class PhoC extends PhoP { public $x { #[\Override] get => 2; #[\Override] set { } } }
echo "unreached\n";
?>
--EXPECTF--
%APhoC::$x::set() has #[\Override] attribute, but no matching parent method exists in %s on line 3%A
