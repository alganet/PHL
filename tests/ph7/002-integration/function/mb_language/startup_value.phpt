--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_language() starts from the mbstring.language the configuration gave
--INI--
mbstring.language=Deutsch
--FILE--
<?php
var_dump(mb_language(), ini_get("mbstring.language"));
?>
--EXPECT--
string(6) "German"
string(7) "Deutsch"
