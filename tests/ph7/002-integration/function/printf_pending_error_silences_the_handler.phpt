--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Once a printf-family conversion fails, the rest of the format calls no error handler
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* php's format runs to its end with the Error for an object with no
 * __toString() pending, and calls no userland function meanwhile: a later
 * "Array to string conversion" is neither handled nor printed. (The format is a
 * variable, so this is the function itself and not php's compile-time
 * concatenation.) */
set_error_handler(function ($n, $s) { echo "handler: $s\n"; throw new ErrorException($s); });
$fmt = "%s-%s";
try { var_dump(sprintf($fmt, new stdClass, [])); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { printf($fmt, new stdClass, []); } catch (Throwable $e) { echo "\n", get_class($e), ": ", $e->getMessage(), "\n"; }
try { var_dump(vsprintf($fmt, [new stdClass, []])); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { var_dump(sprintf($fmt, [], new stdClass)); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
--EXPECT--
Error: Object of class stdClass could not be converted to string
-Array
Error: Object of class stdClass could not be converted to string
Error: Object of class stdClass could not be converted to string
handler: Array to string conversion
ErrorException: Array to string conversion
