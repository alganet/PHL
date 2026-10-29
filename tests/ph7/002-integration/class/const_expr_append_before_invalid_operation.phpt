--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An append in a property default is the fatal php names before the default's invalid operation
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class F {
    private $a = 1;
    private $b = $z + A[];
}
--EXPECTF--

Fatal error: Cannot use [] for reading in %s on line 4
Stack trace:
#0 {main}
