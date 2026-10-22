--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The configuration's values go through the same refusals at startup, and the directive keeps its default
--DESCRIPTION--
The configuration's values meet the same rules at startup. variables_order
and arg_separator.input refuse the empty string, max_input_vars a negative
number, precision anything below -1, and syslog.facility a name it does not
know. session.gc_divisor's refusal is reported as "PHP Startup: ...". PHL kept
each of these values.
--INI--
display_errors=stderr
display_startup_errors=1
log_errors=0
variables_order=
arg_separator.input=
max_input_vars=-5
precision=-4
syslog.facility=bogus
session.gc_divisor=0
--FILE--
<?php
foreach (['variables_order', 'arg_separator.input', 'max_input_vars', 'precision', 'syslog.facility', 'session.gc_divisor'] as $d) {
    echo $d, ' = ', var_export(ini_get($d), true), "\n";
}
?>
--EXPECT--
Warning: PHP Startup: session.gc_divisor must be greater than 0 in Unknown on line 0
variables_order = 'EGPCS'
arg_separator.input = '&'
max_input_vars = '1000'
precision = '14'
syslog.facility = 'LOG_USER'
session.gc_divisor = '100'
