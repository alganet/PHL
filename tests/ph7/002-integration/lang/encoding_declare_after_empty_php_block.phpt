--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty <?php ?> block is a statement, so declare(encoding) after it comes too late
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php ?>
<?php declare(encoding="UTF-8"); echo "ok\n";
--EXPECTF--

Warning: declare(encoding=...) ignored because Zend multibyte feature is turned off by settings in %s on line 2

Fatal error: Encoding declaration pragma must be the very first statement in the script in %s on line 2
Stack trace:
#0 {main}
