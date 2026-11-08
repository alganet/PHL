--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A function declared again at run time is refused on the line its declaration starts
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class K {
    function m() {
        function c($x,
            $y) { return 1; }
        echo "declared\n";
        return 0;
    }
}
(new K)->m();
(new K)->m();
--EXPECTF--
declared

Fatal error: Cannot redeclare function c() (previously declared in %s:4) in %s on line 4
Stack trace:
#0 %s(11): K->m()
#1 {main}
