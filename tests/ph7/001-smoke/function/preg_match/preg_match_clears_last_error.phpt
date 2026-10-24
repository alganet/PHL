--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
preg_match() clears the last PCRE error on every match, a miss included
--FILE--
<?php
/* php clears the last PCRE error at the start of every match, so a miss after
 * a failed call reports no error -- the failure does not linger. */
$plR = @preg_replace('/./u', '', "\xC3");
echo var_export($plR, true), ' ', preg_last_error_msg(), "\n";
$plR = preg_match('/x/', 'abc');
echo var_export($plR, true), ' ', preg_last_error_msg(), "\n";
@preg_match('/./u', "\xFF");
echo preg_last_error(), ' ';
preg_match('/a/', 'a');
echo preg_last_error(), ' ';
@preg_match('/./u', "\xFF");
preg_match('/q/', 'a', $plM, 0, 0);
echo preg_last_error(), "\n";
?>
--EXPECT--
NULL Malformed UTF-8 characters, possibly incorrectly encoded
0 No error
4 0 0
