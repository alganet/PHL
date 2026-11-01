--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A backed property may not pair a by-reference get hook with a set hook
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Backed {
    public $a = [] {
        set {
            $this->a = $value;
        }
        &get {
            return $this->a;
        }
    }
}
echo "unreached\n";
--EXPECTF--

Fatal error: Get hook of backed property Backed::a with set hook may not return by reference in %s on line 9
Stack trace:
#0 {main}
