--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference get hook beside a set hook is refused when the parent makes the property backed
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Plain {
    public $value;
}

class Hooked extends Plain {
    private $store;
    public $value {
        &get => $this->store;
        set { $this->store = $value; }
    }
}

echo "unreachable\n";
?>
--EXPECTF--

Fatal error: Get hook of backed property Hooked::value with set hook may not return by reference in %s on line 6
Stack trace:
#0 {main}
