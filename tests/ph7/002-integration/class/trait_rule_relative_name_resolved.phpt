--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A qualified trait rule name is resolved, not matched by its last segments
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
namespace N\M;
trait A { public function m(){ echo __METHOD__, PHP_EOL; } }
trait B { public function m(){ echo __METHOD__, PHP_EOL; } }
class Foo { use A, B { M\A::m insteadof B; } }
echo "unreached\n";
--EXPECTF--

Fatal error: Could not find trait N\M\M\A in %s on line 5
Stack trace:
#0 {main}
