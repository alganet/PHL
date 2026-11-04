--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A date string of blanks is php's "Empty string", not "now"
--FILE--
<?php
/* php trims the string first and refuses what is left when nothing is:
 * strtotime() is false, the constructor and modify() throw, date_parse()
 * reports the error. Only the constructors' literally empty string is "now". */
date_default_timezone_set('UTC');
foreach (["", " ", "\n", " \t "] as $s) {
    echo json_encode($s), ": strtotime=", var_export(strtotime($s, 1000), true);
    try { new DateTime($s); echo " ctor=ok"; } catch (Exception $e) { echo " ctor=", json_encode($e->getMessage()); }
    try { echo " modify=", (new DateTime('@1000'))->modify($s)->format('U'); } catch (Exception $e) { echo json_encode($e->getMessage()); }
    $p = date_parse($s);
    echo " date_parse=", $p['error_count'], json_encode($p['errors']), "\n";
}
--EXPECT--
"": strtotime=false ctor=ok modify="DateTime::modify(): Failed to parse time string () at position 0 ( ): Empty string" date_parse=1["Empty string"]
" ": strtotime=false ctor="Failed to parse time string ( ) at position 0 ( ): Empty string" modify="DateTime::modify(): Failed to parse time string ( ) at position 0 ( ): Empty string" date_parse=1["Empty string"]
"\n": strtotime=false ctor="Failed to parse time string (\n) at position 0 ( ): Empty string" modify="DateTime::modify(): Failed to parse time string (\n) at position 0 ( ): Empty string" date_parse=1["Empty string"]
" \t ": strtotime=false ctor="Failed to parse time string ( \t ) at position 0 ( ): Empty string" modify="DateTime::modify(): Failed to parse time string ( \t ) at position 0 ( ): Empty string" date_parse=1["Empty string"]
