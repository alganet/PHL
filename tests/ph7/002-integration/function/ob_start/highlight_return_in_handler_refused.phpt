--TEST--
A builtin that collects its answer in an output buffer is refused inside an output handler, and the fatal reaches the client
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
zend.exception_ignore_args=1
--FILE--
<?php
ob_start(function ($buffer) {
    $answer = highlight_string("<?php echo 1;", true);
    return "[$answer]";
});
echo "x";
ob_end_flush();
echo "not reached\n";
?>
--EXPECTF--

Fatal error: highlight_string(): Cannot use output buffering in output buffering display handlers in %s on line 3
Stack trace:
#0 %s(3): highlight_string()
#1 [internal function]: {closure:%s:2}()
#2 %s(7): ob_end_flush()
#3 {main}
