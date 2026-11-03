--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
func_num_args() run as a shutdown function is refused as a dynamic call
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* php's scope test asks whether the CALLER is code; a shutdown function has no
 * PHP frame under it at all, so it passes that test and meets the dynamic-call
 * refusal. From the script itself the scope error still comes first. */
function probe() {
    try { $f = 'func_num_args'; $f(); } catch (Error $e) { echo $e->getMessage(), "\n"; }
}
probe();
try { func_num_args(); } catch (Error $e) { echo $e->getMessage(), "\n"; }
try { call_user_func('func_get_args'); } catch (Error $e) { echo $e->getMessage(), "\n"; }
register_shutdown_function(function () { echo "first\n"; });
register_shutdown_function('func_num_args');
register_shutdown_function(function () { echo "never\n"; });
echo "end\n";
--EXPECT--
Cannot call func_num_args() dynamically
func_num_args() must be called from a function context
func_get_args() cannot be called from the global scope
end
first

Fatal error: Uncaught Error: Cannot call func_num_args() dynamically in [no active file]:0
Stack trace:
#0 [internal function]: func_num_args()
#1 {main}
  thrown in [no active file] on line 0
