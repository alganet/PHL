--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DateTime::format("") is the empty string, as date("") is
--FILE--
<?php
/* A format that writes nothing is the empty string at every door. */
$dfD = new DateTime('@0');
var_dump(date('', 0), gmdate(''), $dfD->format(''), date_format($dfD, ''), (new DateTimeImmutable('@0'))->format(''));
?>
--EXPECT--
string(0) ""
string(0) ""
string(0) ""
string(0) ""
string(0) ""
