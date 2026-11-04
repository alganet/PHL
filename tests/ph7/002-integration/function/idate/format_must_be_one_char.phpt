--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
idate() wants a one-character format, and warns false for anything else
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* An empty or longer format is php's "idate format is one char"; a single
 * character it does not know -- an int format reads as its digits -- is
 * "Unrecognized date format token". Both answer false. */
date_default_timezone_set('UTC');
$t = 1151366400;
foreach (["", "yy", "Ymd", "1", 1, 0, "[", "Y", "z"] as $format) {
    echo json_encode($format), ": ";
    var_dump(idate($format, $t));
}
--EXPECTF--
"": 
Warning: idate(): idate format is one char in %s on line 9
bool(false)
"yy": 
Warning: idate(): idate format is one char in %s on line 9
bool(false)
"Ymd": 
Warning: idate(): idate format is one char in %s on line 9
bool(false)
"1": 
Warning: idate(): Unrecognized date format token in %s on line 9
bool(false)
1: 
Warning: idate(): Unrecognized date format token in %s on line 9
bool(false)
0: 
Warning: idate(): Unrecognized date format token in %s on line 9
bool(false)
"[": 
Warning: idate(): Unrecognized date format token in %s on line 9
bool(false)
"Y": int(2006)
"z": int(177)
