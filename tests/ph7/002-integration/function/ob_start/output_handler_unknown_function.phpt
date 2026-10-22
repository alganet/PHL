--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
output_handler naming no built-in function is php's request-startup warning, and no buffer is opened
--DESCRIPTION--
A name request startup cannot call -- unknown, a comma list, or a function the
script itself declares, which does not exist yet at that point -- is reported
as "PHP Request Startup: function "..." not found or invalid function name".
No buffer is opened, and output_buffering is not tried in its place.
--INI--
display_errors=stderr
display_startup_errors=1
log_errors=0
output_handler=strtoupper,strrev
output_buffering=4096
--FILE--
<?php
echo ob_get_level(), "\n";
?>
--EXPECT--
Warning: PHP Request Startup: function "strtoupper,strrev" not found or invalid function name in Unknown on line 0
0
