--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
strtotime() and date_parse() read php's "back of" and "front of" times, a quarter past and a quarter to the hour
--FILE--
<?php
/* timelib's `back of H` is a quarter past the hour and `front of H` a quarter
 * to it, with an optional meridian -- told apart by a LOWERCASE 'b' only, so
 * `BACK OF 9` is a quarter to. An hour out of range is kept and warned about. */
date_default_timezone_set('UTC');
foreach (["front of 0", "back of 24", "back of 13pm", "back of  7pm", "backof 7pm", "back  of 7", "back of 7pmx", "back of 7 pm", "front of 07:30", "back of 7pm UTC", "back of 9 tomorrow", "front of 1am", "front of 1pm", "front of 13pm", "BACK of 9", "Back Of 9pm", "back of 9\tpm", "10:00 back of 9", "back of 9 10:00", "back of", "front of x"] as $bqS) { $bqP = date_parse($bqS); echo str_pad(json_encode($bqS), 22), json_encode([$bqP["hour"], $bqP["minute"], $bqP["second"], $bqP["warnings"], $bqP["errors"]]), ' ', var_export(strtotime($bqS, 1700000000), true), "\n"; }
?>
--EXPECT--
"front of 0"          [-1,45,0,{"11":"The parsed time was invalid"},[]] 1699919100
"back of 24"          [24,15,0,{"11":"The parsed time was invalid"},[]] 1700007300
"back of 13pm"        [25,15,0,{"13":"The parsed time was invalid"},[]] 1700010900
"back of  7pm"        [19,0,0,{"5":"Double timezone specification"},["The timezone could not be found in the database"]] false
"backof 7pm"          [19,0,0,[],["The timezone could not be found in the database"]] false
"back  of 7"          [false,false,false,{"6":"Double timezone specification"},{"0":"The timezone could not be found in the database","9":"Unexpected character"}] false
"back of 7pmx"        [7,15,0,[],{"9":"The timezone could not be found in the database"}] false
"back of 7 pm"        [19,15,0,[],[]] 1699989300
"front of 07:30"      [6,45,0,[],{"11":"Unexpected character","12":"Unexpected character","13":"Unexpected character"}] false
"back of 7pm UTC"     [19,15,0,[],[]] 1699989300
"back of 9 tomorrow"  [0,0,0,[],[]] 1700006400
"front of 1am"        [0,45,0,[],[]] 1699922700
"front of 1pm"        [12,45,0,[],[]] 1699965900
"front of 13pm"       [12,45,0,[],[]] 1699965900
"BACK of 9"           [8,45,0,[],[]] 1699951500
"Back Of 9pm"         [20,45,0,[],[]] 1699994700
"back of 9\tpm"       [21,15,0,[],[]] 1699996500
"10:00 back of 9"     [9,15,0,[],[]] 1699953300
"back of 9 10:00"     [9,15,0,[],{"10":"Double time specification"}] false
"back of"             [false,false,false,{"5":"Double timezone specification"},["The timezone could not be found in the database"]] false
"front of x"          [false,false,false,{"6":"Double timezone specification"},{"0":"The timezone could not be found in the database","9":"Double timezone specification"}] false
