--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A relative number may carry a run of signs, each minus flipping it
--FILE--
<?php
/* php's relative number is [+-]* then blanks then digits: "+-60 minutes"
 * is -60, "--60" is +60; a sign after a blank ("+ -1") is no number. */
date_default_timezone_set("UTC"); $ts = 946728000;
foreach (["+-60 minutes", "-+60 minutes", "--60 minutes", "+++1 day", "-+-1 day", "+-1 week", "- 1 day", "+ -1 day", "+-1 weekday", "+-2 sec", "+-1 month +-1 day"] as $s) { $r = strtotime($s, $ts); echo str_pad($s, 20), $r === false ? "false" : date("Y-m-d H:i:s", $r), "\n"; }
var_dump((new DateTime("2000-01-01", new DateTimeZone("UTC")))->modify("+-1 day")->format("Y-m-d"));
--EXPECT--
+-60 minutes        2000-01-01 11:00:00
-+60 minutes        2000-01-01 11:00:00
--60 minutes        2000-01-01 13:00:00
+++1 day            2000-01-02 12:00:00
-+-1 day            2000-01-02 12:00:00
+-1 week            1999-12-25 12:00:00
- 1 day             1999-12-31 12:00:00
+ -1 day            false
+-1 weekday         1999-12-31 12:00:00
+-2 sec             2000-01-01 11:59:58
+-1 month +-1 day   1999-11-30 12:00:00
string(10) "1999-12-31"
