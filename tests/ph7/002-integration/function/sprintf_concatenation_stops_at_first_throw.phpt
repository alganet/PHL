--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A sprintf() php compiles into concatenation stops converting at its first throw
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* With a literal format of only %s and %d placeholders php compiles sprintf()
 * into a concatenation, which converts its operands in order and stops at the
 * first throw: no "Array to string conversion" for an array after an object
 * that cannot be a string, and no __toString() for a later object. */
class Loud { function __toString(): string { echo "[toString]"; return "t"; } }
try { var_dump(sprintf("%s-%s", new stdClass, [])); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { var_dump(sprintf("%s|%s|%s", [], new stdClass, new Loud)); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
set_error_handler(function ($n, $s) { echo "handler: $s\n"; throw new ErrorException($s); });
try { var_dump(sprintf("%s-%s", new stdClass, [])); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { var_dump(sprintf("%s|%s", [], new Loud)); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
--EXPECTF--
Error: Object of class stdClass could not be converted to string

Warning: Array to string conversion in %s on line 8
Error: Object of class stdClass could not be converted to string
Error: Object of class stdClass could not be converted to string
handler: Array to string conversion
ErrorException: Array to string conversion
