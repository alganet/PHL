--TEST--
A php:// stream name is matched as written, with no blanks trimmed off either end
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
foreach (["php:// memory", "php://memory ", "php://stdin ", " php://memory", "php://temp ", "php://tempx", "php://MEMORY"] as $u) {
    $r = @fopen($u, "w+");
    echo json_encode($u), " => ", is_resource($r) ? "res" : "false", "\n";
}
var_dump(fopen("php://output ", "w"));
?>
--EXPECTF--
"php:\/\/ memory" => false
"php:\/\/memory " => false
"php:\/\/stdin " => false
" php:\/\/memory" => false
"php:\/\/temp " => res
"php:\/\/tempx" => res
"php:\/\/MEMORY" => res

Warning: fopen(): Invalid php:// URL specified in %s on line %d

Warning: fopen(php://output ): Failed to open stream: operation failed in %s on line %d
bool(false)
