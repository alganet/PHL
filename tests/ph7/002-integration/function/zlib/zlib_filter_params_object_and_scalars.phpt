--TEST--
zlib filters read an object's properties like an array, a string or float level, and warn in memory/window/level order
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--EXTENSIONS--
zlib
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class P { public $memory = 6; public $window = 15; public $level = 6; }
class Q { private $level = 99; public $memory = 0; }
foreach ([new P, new Q, ['level'=>10,'memory'=>10,'window'=>40], ['window'=>40], "7", "x", 3.9, 12.5, true, null, ['window'=>-20]] as $prm) {
  foreach (['zlib.deflate','zlib.inflate'] as $n) {
    $fp = fopen('php://memory','w+');
    $f = stream_filter_append($fp, $n, STREAM_FILTER_WRITE, $prm);
    echo $n, " ", json_encode($prm), " ", is_resource($f) ? "res" : var_export($f, true), "\n";
  }
}
// Both ends of one write chain take an object, as php's own test does.
$p = new P;
$fp = fopen('php://memory', 'w+');
stream_filter_append($fp, 'zlib.deflate', STREAM_FILTER_WRITE, $p);
stream_filter_append($fp, 'zlib.inflate', STREAM_FILTER_WRITE, $p);
fwrite($fp, "Hello world, hopefully not broken\n");
fflush($fp);
rewind($fp);
echo stream_get_contents($fp);
?>
--EXPECTF--
zlib.deflate {"memory":6,"window":15,"level":6} res
zlib.inflate {"memory":6,"window":15,"level":6} res

Warning: stream_filter_append(): Invalid parameter given for memory level (0) in %s on line %d
zlib.deflate {"memory":0} res
zlib.inflate {"memory":0} res

Warning: stream_filter_append(): Invalid parameter given for memory level (10) in %s on line %d

Warning: stream_filter_append(): Invalid parameter given for window size (40) in %s on line %d

Warning: stream_filter_append(): Invalid compression level specified. (10) in %s on line %d
zlib.deflate {"level":10,"memory":10,"window":40} res
zlib.inflate {"level":10,"memory":10,"window":40} res

Warning: stream_filter_append(): Invalid parameter given for window size (40) in %s on line %d
zlib.deflate {"window":40} res
zlib.inflate {"window":40} res
zlib.deflate "7" res
zlib.inflate "7" res
zlib.deflate "x" res
zlib.inflate "x" res
zlib.deflate 3.9 res
zlib.inflate 3.9 res

Warning: stream_filter_append(): Invalid compression level specified. (12) in %s on line %d
zlib.deflate 12.5 res
zlib.inflate 12.5 res

Warning: stream_filter_append(): Invalid filter parameter, ignored in %s on line %d
zlib.deflate true res
zlib.inflate true res

Warning: stream_filter_append(): Invalid filter parameter, ignored in %s on line %d
zlib.deflate null res
zlib.inflate null res

Warning: stream_filter_append(): Invalid parameter given for window size (-20) in %s on line %d
zlib.deflate {"window":-20} res

Warning: stream_filter_append(): Invalid parameter given for window size (-20) in %s on line %d
zlib.inflate {"window":-20} res
Hello world, hopefully not broken
