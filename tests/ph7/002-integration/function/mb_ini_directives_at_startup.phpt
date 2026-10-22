--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring.* directives at startup: detect_order sets the starting order, a bad language is refused
--INI--
mbstring.detect_order=UTF-8,ISO-8859-1
mbstring.language=nope
--FILE--
<?php
// A startup detect_order is the order the run begins with; a startup language
// php does not know is refused, and the directive reads back as its default.
echo mb_internal_encoding(), ' | ', mb_http_output(), ' | ', json_encode(mb_http_input('I')), ' | ',
    json_encode(mb_detect_order()), ' | ', ini_get('mbstring.language'), "\n";
--EXPECT--
UTF-8 | UTF-8 | ["UTF-8"] | ["UTF-8","ISO-8859-1"] | neutral
