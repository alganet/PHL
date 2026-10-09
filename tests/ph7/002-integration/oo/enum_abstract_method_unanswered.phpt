--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An enum leaving an interface method unimplemented says it must implement it
--DESCRIPTION--
An enum cannot be declared abstract, so php's sentence is the "must implement"
one, and it names the enum as an Enum.
--FILE--
<?php
interface EamuI { function f(); }
enum EamuE implements EamuI { case X; }
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Enum EamuE must implement 1 abstract method (EamuI::f) in %s on line 3%A
