--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A deprecated exception handler is reported with no location
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
#[\Deprecated]
function inner() { return "inner"; }
#[\Deprecated("install another")]
function on_uncaught($e) {
    echo "handled: ", $e->getMessage(), " via ", inner(), "\n";
}
set_exception_handler('on_uncaught');
throw new RuntimeException("boom");
--EXPECTF--

Deprecated: Function on_uncaught() is deprecated, install another in Unknown on line 0
handled: boom via 
Deprecated: Function inner() is deprecated in %s on line 6
inner
