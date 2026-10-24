--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
strtotime() and date_parse() read php's common-log-format stamp, 10/Oct/2000:13:55:36 -0700
--FILE--
<?php
/* php's clf -- the common log format stamp, D[D]/Mon/YYYY:HH:MM:SS and a zone
 * correction -- is one token. Its zone is part of the stamp and is not
 * counted as a zone token, so a zone written after it is the first one and
 * replaces it without a "Double timezone specification" warning. */
date_default_timezone_set('UTC');
foreach (['10/Oct/2000:13:55:36 -0700', '1/Oct/2000:13:55:36 -0700', '10/oct/2000:13:55:36 -07', '10/Oct/2000:13:55:36 GMT+0200', '10/Oct/2000:13:55:36 +05:30',
          '10/Oct/2000:13:55:36', '32/Oct/2000:13:55:36 -0700', '10/Oct/2000:13:55:36 -0700 UTC', '10/Oct/2000:13:55:36 -0700 +0100',
          '10/Oct/2000:13:55:36 -0700 extra', 'UTC 10/Oct/2000:13:55:36 -0700'] as $clS) {
    echo json_encode($clS), ' ', var_export(strtotime($clS, 1700000000), true), ' ', json_encode(date_parse($clS)), "\n";
}
?>
--EXPECT--
"10\/Oct\/2000:13:55:36 -0700" 971211336 {"year":2000,"month":10,"day":10,"hour":13,"minute":55,"second":36,"fraction":0,"warning_count":0,"warnings":[],"error_count":0,"errors":[],"is_localtime":true,"zone_type":1,"zone":-25200,"is_dst":false}
"1\/Oct\/2000:13:55:36 -0700" 970433736 {"year":2000,"month":10,"day":1,"hour":13,"minute":55,"second":36,"fraction":0,"warning_count":0,"warnings":[],"error_count":0,"errors":[],"is_localtime":true,"zone_type":1,"zone":-25200,"is_dst":false}
"10\/oct\/2000:13:55:36 -07" 971211336 {"year":2000,"month":10,"day":10,"hour":13,"minute":55,"second":36,"fraction":0,"warning_count":0,"warnings":[],"error_count":0,"errors":[],"is_localtime":true,"zone_type":1,"zone":-25200,"is_dst":false}
"10\/Oct\/2000:13:55:36 GMT+0200" 971178936 {"year":2000,"month":10,"day":10,"hour":13,"minute":55,"second":36,"fraction":0,"warning_count":0,"warnings":[],"error_count":0,"errors":[],"is_localtime":true,"zone_type":1,"zone":7200,"is_dst":false}
"10\/Oct\/2000:13:55:36 +05:30" 971166336 {"year":2000,"month":10,"day":10,"hour":13,"minute":55,"second":36,"fraction":0,"warning_count":0,"warnings":[],"error_count":0,"errors":[],"is_localtime":true,"zone_type":1,"zone":19800,"is_dst":false}
"10\/Oct\/2000:13:55:36" false {"year":false,"month":10,"day":false,"hour":20,"minute":0,"second":0,"fraction":false,"warning_count":1,"warnings":{"21":"The parsed date was invalid"},"error_count":6,"errors":{"0":"Unexpected character","1":"Unexpected character","2":"Unexpected character","6":"Unexpected character","11":"Unexpected character","12":"Double time specification"},"is_localtime":false}
"32\/Oct\/2000:13:55:36 -0700" false {"year":2000,"month":10,"day":2,"hour":13,"minute":55,"second":36,"fraction":0,"warning_count":0,"warnings":[],"error_count":1,"errors":["Unexpected character"],"is_localtime":true,"zone_type":1,"zone":-25200,"is_dst":false}
"10\/Oct\/2000:13:55:36 -0700 UTC" 971186136 {"year":2000,"month":10,"day":10,"hour":13,"minute":55,"second":36,"fraction":0,"warning_count":0,"warnings":[],"error_count":0,"errors":[],"is_localtime":true,"zone_type":3,"tz_abbr":"UTC","tz_id":"UTC"}
"10\/Oct\/2000:13:55:36 -0700 +0100" 971182536 {"year":2000,"month":10,"day":10,"hour":13,"minute":55,"second":36,"fraction":0,"warning_count":0,"warnings":[],"error_count":0,"errors":[],"is_localtime":true,"zone_type":1,"zone":3600,"is_dst":false}
"10\/Oct\/2000:13:55:36 -0700 extra" false {"year":2000,"month":10,"day":10,"hour":13,"minute":55,"second":36,"fraction":0,"warning_count":0,"warnings":[],"error_count":1,"errors":{"27":"The timezone could not be found in the database"},"is_localtime":true,"zone_type":1,"zone":0,"is_dst":false}
"UTC 10\/Oct\/2000:13:55:36 -0700" 971211336 {"year":2000,"month":10,"day":10,"hour":13,"minute":55,"second":36,"fraction":0,"warning_count":0,"warnings":[],"error_count":0,"errors":[],"is_localtime":true,"zone_type":1,"zone":-25200,"is_dst":false}
