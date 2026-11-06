--TEST--
include refuses php://stdin, php://input and php://fd/N while allow_url_include is off
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
--STDIN--
<?php echo "INCLUDED\n"; return 5;
--FILE--
<?php
var_dump(include "php://fd/0");
var_dump(include "php://stdin");
var_dump(include "PHP://Input");
var_dump(include "php://fd/x");
var_dump(include_once "php://stdin");
var_dump(include "php://memory");
var_dump(file_get_contents("php://stdin"));
?>
--EXPECTF--

Warning: include(php://fd/0): Failed to open stream: operation failed in %s on line %d

Warning: include(): Failed opening 'php://fd/0' for inclusion (include_path='%s') in %s on line %d
bool(false)

Warning: include(php://stdin): Failed to open stream: operation failed in %s on line %d

Warning: include(): Failed opening 'php://stdin' for inclusion (include_path='%s') in %s on line %d
bool(false)

Warning: include(PHP://Input): Failed to open stream: operation failed in %s on line %d

Warning: include(): Failed opening 'PHP://Input' for inclusion (include_path='%s') in %s on line %d
bool(false)

Warning: include(php://fd/x): Failed to open stream: operation failed in %s on line %d

Warning: include(): Failed opening 'php://fd/x' for inclusion (include_path='%s') in %s on line %d
bool(false)

Warning: include_once(php://stdin): Failed to open stream: operation failed in %s on line %d

Warning: include_once(): Failed opening 'php://stdin' for inclusion (include_path='%s') in %s on line %d
bool(false)
int(1)
string(34) "<?php echo "INCLUDED\n"; return 5;"
