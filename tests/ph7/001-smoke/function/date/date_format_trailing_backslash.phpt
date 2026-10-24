--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
date() and DateTime::format() write a NUL byte for a backslash that ends the format, as php does
--FILE--
<?php
/* A backslash escapes the next format character -- and one that ENDS the
 * format escapes the format's terminating NUL, which php writes. */
$dbD = new DateTime('@0');
foreach (['\\', 'a\\', 'd\\', '\\\\', '\\d\\'] as $dbF) {
    echo json_encode($dbF), ' ', bin2hex(date($dbF, 0)), ' ', bin2hex($dbD->format($dbF)), ' ', bin2hex(gmdate($dbF, 0)), "\n";
}
?>
--EXPECT--
"\\" 00 00 00
"a\\" 616d00 616d00 616d00
"d\\" 303100 303100 303100
"\\\\" 5c 5c 5c
"\\d\\" 6400 6400 6400
