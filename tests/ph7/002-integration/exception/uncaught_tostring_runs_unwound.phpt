--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An uncaught throwable's own __toString() runs once the throw has unwound every frame: a throw from inside it is reported with `[internal function]` over {main}, not the frames the original throw left
--FILE--
<?php
class E extends Exception { function __toString(): string { throw new RuntimeException("from toString"); } }
function inner() { throw new E("orig"); }
function outer() { try { inner(); } catch (RuntimeException $r) { echo "never: an unwound frame does not catch\n"; } }
outer();
--EXPECTF--
PHP Fatal error:  Uncaught RuntimeException: from toString in %s:2
Stack trace:
#0 [internal function]: E->__toString()
#1 {main}
  thrown in %s on line 2
