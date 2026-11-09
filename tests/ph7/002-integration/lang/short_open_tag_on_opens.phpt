--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
With short_open_tag on a bare <? opens PHP, and token_get_all() names it T_OPEN_TAG by itself
--INI--
short_open_tag=1
--FILE--
<?php echo ini_get("short_open_tag"), "\n";
foreach (token_get_all("a<? b; ?>c<?\nd;<?phpx e") as $t) echo is_array($t) ? token_name($t[0]) . "(" . json_encode($t[1]) . ") " : "$t ";
echo "\n";
?>
<? echo "short tag runs\n"; ?>
<?
echo "and on its own line\n";
--EXPECT--
1
T_INLINE_HTML("a") T_OPEN_TAG("<?") T_WHITESPACE(" ") T_STRING("b") ; T_WHITESPACE(" ") T_CLOSE_TAG("?>") T_INLINE_HTML("c") T_OPEN_TAG("<?") T_WHITESPACE("\n") T_STRING("d") ; < ? T_STRING("phpx") T_WHITESPACE(" ") T_STRING("e") 
short tag runs
and on its own line
