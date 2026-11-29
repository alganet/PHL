--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A browscap file that cannot be opened stops php from starting
--INI--
browscap=tests/ph7/002-integration/function/no_such_browscap_file.ini
display_startup_errors=0
--FILE--
<?php
// php opens the browscap file as the standard module starts: one it cannot
// open is a warning and then "Unable to start standard module", and the
// script never runs. display_startup_errors is pinned off, as php.ini-production
// has it: with it on, display_errors=1 shows these instead of logging them.
echo "the script ran\n";
var_dump(get_browser('Mozilla/5.0'));
?>
--EXPECT--
PHP Warning:  Cannot open "tests/ph7/002-integration/function/no_such_browscap_file.ini" for reading in Unknown on line 0
PHP Fatal error:  Unable to start standard module in Unknown on line 0
