--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring.* directives at startup: deprecations said once, refused values back to the default
--INI--
error_reporting=-1
mbstring.internal_encoding=ISO-8859-1
mbstring.http_input=nope
mbstring.http_output=nope
mbstring.detect_order=UTF-8,ISO-8859-1
mbstring.language=nope
--FILE--
<?php
// A deprecated directive given at startup says so once; a refused value puts
// the directive back to its default, so the bad input/output names derive the
// encodings again and the bad language reads back as neutral.
echo mb_internal_encoding(), ' | ', mb_http_output(), ' | ', json_encode(mb_http_input('I')), ' | ',
    json_encode(mb_detect_order()), ' | ', ini_get('mbstring.language'), "\n";
--EXPECTF--
PHP Deprecated:  PHP Startup: Use of mbstring.http_input is deprecated in %s on line %d
PHP Warning:  PHP Startup: INI setting contains invalid encoding "nope" in %s on line %d
PHP Deprecated:  PHP Startup: Use of mbstring.http_output is deprecated in %s on line %d
PHP Deprecated:  PHP Startup: Use of mbstring.internal_encoding is deprecated in %s on line %d
ISO-8859-1 | UTF-8 | ["UTF-8"] | ["UTF-8","ISO-8859-1"] | neutral
