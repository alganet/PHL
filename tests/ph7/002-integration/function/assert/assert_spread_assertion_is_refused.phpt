--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
assert() whose only argument is unpacked is refused: its description would follow the unpacking
--INI--
zend.assertions=1
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
echo "not reached\n";
assert(
    ...[false]
);
?>
--EXPECTF--
Fatal error: Cannot use positional argument after argument unpacking in %s on line 4
