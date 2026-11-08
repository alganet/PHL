--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A pipe as the source of a by-reference destructuring is a temporary in write context
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
function &arr() { static $a = [[1], [2]]; return $a; }
echo "never\n";
[[&$p]] = 1 |> (fn($x) => arr());
--EXPECTF--

Fatal error: Cannot use temporary expression in write context in %s on line 4
Stack trace:
#0 {main}
