--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
stream_is_local() reads anything but a stream as a path
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$b = 1; var_dump(stream_is_local($b), $b);
var_dump(stream_is_local(1.5), stream_is_local(true), stream_is_local(null), stream_is_local('http://x'), stream_is_local(fopen(__FILE__, 'r')));
var_dump(stream_is_local([1]));
$o = new class { function __toString() { return 'https://x'; } }; var_dump(stream_is_local($o));
try { var_dump(stream_is_local(new stdClass)); } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
--EXPECTF--
bool(true)
int(1)
bool(true)
bool(true)
bool(true)
bool(false)
bool(true)

Warning: Array to string conversion in %s on line 4
bool(true)
bool(false)
Error: Object of class stdClass could not be converted to string
