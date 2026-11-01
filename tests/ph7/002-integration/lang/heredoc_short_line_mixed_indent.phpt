--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A short heredoc line that mixes a tab into space indentation is refused as mixed
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
echo "unreached\n";
$s = <<<EOT
    a
 	
    EOT;
--EXPECTF--

Parse error: Invalid indentation - tabs and spaces cannot be mixed in %s on line 5
