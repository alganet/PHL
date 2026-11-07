--TEST--
The write chain's head gets $consumed as 0, and fwrite() answers what it put there
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
class f extends php_user_filter {
    public static $add = 0;
    function filter($in, $out, &$consumed, $closing): int {
        echo "  consumed in=", json_encode($consumed), " closing=", json_encode($closing), "\n";
        while ($b = stream_bucket_make_writeable($in)) {
            $consumed += self::$add ?: 0;
            stream_bucket_append($out, $b);
        }
        return PSFS_PASS_ON;
    }
}
class g extends f {}
stream_filter_register('f', 'f');
stream_filter_register('g', 'g');
foreach ([0, 2, 100] as $add) {
    f::$add = $add;
    echo "add=$add\n";
    $s = fopen('php://memory', 'wb+');
    stream_filter_append($s, 'f', STREAM_FILTER_WRITE);
    stream_filter_append($s, 'g', STREAM_FILTER_WRITE);
    var_dump(fwrite($s, "hello"));
    echo " read:\n";
    $r = fopen('php://memory', 'wb+'); fwrite($r, "abc"); rewind($r);
    stream_filter_append($r, 'f', STREAM_FILTER_READ);
    fread($r, 10);
    echo " close:\n";
    fclose($s);
}
--EXPECT--
add=0
  consumed in=0 closing=false
  consumed in=null closing=false
int(0)
 read:
  consumed in=null closing=false
  consumed in=null closing=true
 close:
  consumed in=0 closing=true
  consumed in=null closing=true
add=2
  consumed in=0 closing=false
  consumed in=null closing=false
int(2)
 read:
  consumed in=null closing=false
  consumed in=null closing=true
 close:
  consumed in=0 closing=true
  consumed in=null closing=true
add=100
  consumed in=0 closing=false
  consumed in=null closing=false
int(100)
 read:
  consumed in=null closing=false
  consumed in=null closing=true
 close:
  consumed in=0 closing=true
  consumed in=null closing=true
