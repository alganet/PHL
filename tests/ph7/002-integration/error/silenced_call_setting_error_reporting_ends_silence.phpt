--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A level set by error_reporting() inside a silenced call ends the silence
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
error_reporting(E_ALL & ~E_DEPRECATED);
function loud() {
    var_dump(error_reporting());
    error_reporting(E_ALL);
    echo $missing;
    var_dump(error_reporting());
}
@loud();
var_dump(error_reporting());
echo @$gone, "after loud\n";
--EXPECTF--
int(4437)

Warning: Undefined variable $missing in %s on line 6
int(30719)
int(30719)
after loud
