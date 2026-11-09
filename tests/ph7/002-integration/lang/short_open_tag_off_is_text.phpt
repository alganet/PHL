--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
With short_open_tag off a bare <? is text to the compiler and to token_get_all(); <?php and <?= still open
--INI--
short_open_tag=0
--FILE--
A<? echo "short"; ?>B<?= "eq" ?>C<?php echo "full"; ?>D<?xml version="1.0"?>E<?phpx F
<?php echo ini_get("short_open_tag"), "\n"; var_dump(ini_set("short_open_tag", "1"));
foreach (token_get_all("a<? b ?>c<?= 1 ?>") as $t) echo is_array($t) ? token_name($t[0]) . "(" . json_encode($t[1]) . ") " : "$t ";
echo "\n";
--EXPECT--
A<? echo "short"; ?>BeqCfullD<?xml version="1.0"?>E<?phpx F
0
bool(false)
T_INLINE_HTML("a<? b ?>c") T_OPEN_TAG_WITH_ECHO("<?=") T_WHITESPACE(" ") T_LNUMBER("1") T_WHITESPACE(" ") T_CLOSE_TAG("?>") 
