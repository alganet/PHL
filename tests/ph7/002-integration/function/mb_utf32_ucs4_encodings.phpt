--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
UTF-32 and UCS-4, each as a plain, a BE and an LE name: UTF-32 refuses a surrogate or a value past U+10FFFF, UCS-4 takes any 32-bit value but 0xFFFFFFFF, a trailing partial unit is one error character, the plain names read a byte-order mark when converting, and a search takes every value UTF-8 cannot carry for an error character
--SKIPIF--
<?php if (!extension_loaded('mbstring')) die('skip mbstring required'); ?>
--FILE--
<?php
$E = ['UTF-32','UTF-32BE','UTF-32LE','UCS-4','UCS-4BE','UCS-4LE'];
echo json_encode(array_values(array_intersect(mb_list_encodings(), ['UCS-4','UCS-4BE','UCS-4LE','UCS-2','UTF-32','UTF-32BE','UTF-32LE','UTF-8']))), "\n";
$ins = ["\x00\x00\x00A\x00\x00", "\x00\x11\x00\x00", "\x00\x00\xD8\x00", "\x80\x00\x00\x00", "\x7F\xFF\xFF\xFF", "\xFF\xFF\xFF\xFF", "\xFF\xFF\xFF\xFE", "\x00\x00\x00a\x00\x00\x00B\x00\x01\xF6\x00", "\x00\x00\x00\xE9\x00\x00\x30\x42"];
foreach ($E as $e) {
  echo "== $e ", json_encode(mb_encoding_aliases($e)), " ", mb_preferred_mime_name($e), "\n";
  echo bin2hex(mb_convert_encoding("A\u{E9}\u{1F600}", $e, 'UTF-8')), " ", bin2hex(mb_convert_encoding("\xD8\x00\x00A", $e, 'UCS-2BE')), "\n";
  foreach ($ins as $in) {
    echo "  ", bin2hex($in), ": len=", mb_strlen($in, $e), " chk=", (int)mb_check_encoding($in, $e), " u8=", bin2hex(mb_convert_encoding($in, 'UTF-8', $e)),
      " u2=", bin2hex(mb_convert_encoding($in, 'UCS-2LE', $e)), " x=", bin2hex(mb_convert_encoding($in, $e === 'UCS-4' ? 'UTF-32' : 'UCS-4', $e)),
      " sub=", bin2hex(mb_substr($in, 1, 1, $e)), " w=", mb_strwidth($in, $e), " ord=", var_export(mb_ord($in, $e), true),
      " up=", bin2hex(mb_strtoupper($in, $e)), " split=", json_encode(array_map('bin2hex', mb_str_split($in, 1, $e))), "\n";
  }
  echo "  chr:";
  foreach ([0x41, 0xD800, 0x10FFFF, 0x110000] as $cp) { $r = mb_chr($cp, $e); echo " ", $r === false ? 'false' : bin2hex($r); }
  echo "\n";
}
echo "BOM: ", bin2hex(mb_convert_encoding("\x00\x00\xFE\xFF\x00\x00\x00A", 'UTF-8', 'UTF-32')), " ", bin2hex(mb_convert_encoding("\xFF\xFE\x00\x00A\x00\x00\x00", 'UTF-8', 'UCS-4')), " ", bin2hex(mb_convert_encoding("\x00\x00\xFE\xFF\x00\x00\x00A", 'UTF-8', 'UTF-32BE')), "\n";
$h = "\x00\x00\xD8\x00\x00\x00\x00\x42"; $n = "\x00\x00\x00A";
foreach (['UCS-4LE','UCS-4BE'] as $e) {
  echo $e, " search: ", mb_substr_count($h, $n, $e), " ", bin2hex((string)mb_strstr($h, $n, false, $e)), " ", var_export(mb_strrpos($h, $n, 0, $e), true), " ", var_export(mb_stripos($h, $n, 0, $e), true), " ", var_export(mb_strpos($h, "?\x00\x00\x00", 0, $e), true), " ", var_export(mb_strpos("\xFF\xFF\xFF\xFF", $n, 0, $e), true), "\n";
}
mb_substitute_character("long");
echo mb_convert_encoding("\x00\x11\x00\x00\x00\x00\x00A", 'UTF-8', 'UCS-4BE'), " ", mb_convert_encoding("\x00\x11\x00\x00\x00\x00\x00A", 'UTF-8', 'UTF-32BE'), "\n";
mb_substitute_character("none");
echo bin2hex(mb_convert_encoding("\x00\x11\x00\x00\x00\x00\x00A", 'UTF-8', 'UCS-4BE')), "\n";
mb_internal_encoding('UTF-32');
echo mb_internal_encoding(), " ", mb_strlen("\x00\x00\x00A\x00\x00\x00B"), "\n";
--EXPECT--
["UCS-4","UCS-4BE","UCS-4LE","UCS-2","UTF-32","UTF-32BE","UTF-32LE","UTF-8"]
== UTF-32 ["utf32"] UTF-32
00000041000000e90001f600 0000d80000000041
  000000410000: len=1 chk=0 u8=413f u2=41003f00 x=000000410000003f sub=0000 w=2 ord=65 up=000000410000003f split=["00000041","0000"]
  00110000: len=1 chk=0 u8=3f u2=3f00 x=0000003f sub= w=1 ord=false up=0000003f split=["00110000"]
  0000d800: len=1 chk=0 u8=3f u2=3f00 x=0000003f sub= w=1 ord=false up=0000003f split=["0000d800"]
  80000000: len=1 chk=0 u8=3f u2=3f00 x=0000003f sub= w=1 ord=false up=0000003f split=["80000000"]
  7fffffff: len=1 chk=0 u8=3f u2=3f00 x=0000003f sub= w=1 ord=false up=0000003f split=["7fffffff"]
  ffffffff: len=1 chk=0 u8=3f u2=3f00 x=0000003f sub= w=1 ord=false up=0000003f split=["ffffffff"]
  fffffffe: len=1 chk=0 u8=3f u2=3f00 x=0000003f sub= w=1 ord=false up=0000003f split=["fffffffe"]
  00000061000000420001f600: len=3 chk=1 u8=6142f09f9880 u2=610042003f00 x=00000061000000420001f600 sub=00000042 w=4 ord=97 up=00000041000000420001f600 split=["00000061","00000042","0001f600"]
  000000e900003042: len=2 chk=1 u8=c3a9e38182 u2=e9004230 x=000000e900003042 sub=00003042 w=3 ord=233 up=000000c900003042 split=["000000e9","00003042"]
  chr: 00000041 0000d800 0010ffff false
== UTF-32BE [] UTF-32BE
00000041000000e90001f600 0000d80000000041
  000000410000: len=1 chk=0 u8=413f u2=41003f00 x=000000410000003f sub=0000 w=2 ord=65 up=000000410000003f split=["00000041","0000"]
  00110000: len=1 chk=0 u8=3f u2=3f00 x=0000003f sub= w=1 ord=false up=0000003f split=["00110000"]
  0000d800: len=1 chk=0 u8=3f u2=3f00 x=0000003f sub= w=1 ord=false up=0000003f split=["0000d800"]
  80000000: len=1 chk=0 u8=3f u2=3f00 x=0000003f sub= w=1 ord=false up=0000003f split=["80000000"]
  7fffffff: len=1 chk=0 u8=3f u2=3f00 x=0000003f sub= w=1 ord=false up=0000003f split=["7fffffff"]
  ffffffff: len=1 chk=0 u8=3f u2=3f00 x=0000003f sub= w=1 ord=false up=0000003f split=["ffffffff"]
  fffffffe: len=1 chk=0 u8=3f u2=3f00 x=0000003f sub= w=1 ord=false up=0000003f split=["fffffffe"]
  00000061000000420001f600: len=3 chk=1 u8=6142f09f9880 u2=610042003f00 x=00000061000000420001f600 sub=00000042 w=4 ord=97 up=00000041000000420001f600 split=["00000061","00000042","0001f600"]
  000000e900003042: len=2 chk=1 u8=c3a9e38182 u2=e9004230 x=000000e900003042 sub=00003042 w=3 ord=233 up=000000c900003042 split=["000000e9","00003042"]
  chr: 00000041 0000d800 0010ffff false
== UTF-32LE [] UTF-32LE
41000000e900000000f60100 00d8000041000000
  000000410000: len=1 chk=0 u8=3f3f u2=3f003f00 x=0000003f0000003f sub=0000 w=2 ord=false up=3f0000003f000000 split=["00000041","0000"]
  00110000: len=1 chk=1 u8=e18480 u2=0011 x=00001100 sub= w=2 ord=4352 up=00110000 split=["00110000"]
  0000d800: len=1 chk=0 u8=3f u2=3f00 x=0000003f sub= w=1 ord=false up=3f000000 split=["0000d800"]
  80000000: len=1 chk=1 u8=c280 u2=8000 x=00000080 sub= w=1 ord=128 up=80000000 split=["80000000"]
  7fffffff: len=1 chk=0 u8=3f u2=3f00 x=0000003f sub= w=1 ord=false up=3f000000 split=["7fffffff"]
  ffffffff: len=1 chk=0 u8=3f u2=3f00 x=0000003f sub= w=1 ord=false up=3f000000 split=["ffffffff"]
  fffffffe: len=1 chk=0 u8=3f u2=3f00 x=0000003f sub= w=1 ord=false up=3f000000 split=["fffffffe"]
  00000061000000420001f600: len=3 chk=0 u8=3f3f3f u2=3f003f003f00 x=0000003f0000003f0000003f sub=00000042 w=3 ord=false up=3f0000003f0000003f000000 split=["00000061","00000042","0001f600"]
  000000e900003042: len=2 chk=0 u8=3f3f u2=3f003f00 x=0000003f0000003f sub=00003042 w=2 ord=false up=3f0000003f000000 split=["000000e9","00003042"]
  chr: 41000000 00d80000 ffff1000 false
== UCS-4 ["ISO-10646-UCS-4","UCS4"] UCS-4
00000041000000e90001f600 0000d80000000041
  000000410000: len=1 chk=0 u8=413f u2=41003f00 x=000000410000003f sub=0000 w=2 ord=65 up=000000410000003f split=["00000041","0000"]
  00110000: len=1 chk=1 u8=3f u2=3f00 x=0000003f sub= w=1 ord=1114112 up=00110000 split=["00110000"]
  0000d800: len=1 chk=1 u8=eda080 u2=00d8 x=0000d800 sub= w=1 ord=55296 up=0000d800 split=["0000d800"]
  80000000: len=1 chk=1 u8=3f u2=3f00 x=0000003f sub= w=1 ord=2147483648 up=80000000 split=["80000000"]
  7fffffff: len=1 chk=1 u8=3f u2=3f00 x=0000003f sub= w=1 ord=2147483647 up=7fffffff split=["7fffffff"]
  ffffffff: len=1 chk=0 u8=3f u2=3f00 x=0000003f sub= w=1 ord=false up=0000003f split=["ffffffff"]
  fffffffe: len=1 chk=1 u8=3f u2=3f00 x=0000003f sub= w=1 ord=4294967294 up=fffffffe split=["fffffffe"]
  00000061000000420001f600: len=3 chk=1 u8=6142f09f9880 u2=610042003f00 x=00000061000000420001f600 sub=00000042 w=4 ord=97 up=00000041000000420001f600 split=["00000061","00000042","0001f600"]
  000000e900003042: len=2 chk=1 u8=c3a9e38182 u2=e9004230 x=000000e900003042 sub=00003042 w=3 ord=233 up=000000c900003042 split=["000000e9","00003042"]
  chr: 00000041 0000d800 0010ffff false
== UCS-4BE ["byte4be"] UCS-4BE
00000041000000e90001f600 0000d80000000041
  000000410000: len=1 chk=0 u8=413f u2=41003f00 x=000000410000003f sub=0000 w=2 ord=65 up=000000410000003f split=["00000041","0000"]
  00110000: len=1 chk=1 u8=3f u2=3f00 x=00110000 sub= w=1 ord=1114112 up=00110000 split=["00110000"]
  0000d800: len=1 chk=1 u8=eda080 u2=00d8 x=0000d800 sub= w=1 ord=55296 up=0000d800 split=["0000d800"]
  80000000: len=1 chk=1 u8=3f u2=3f00 x=80000000 sub= w=1 ord=2147483648 up=80000000 split=["80000000"]
  7fffffff: len=1 chk=1 u8=3f u2=3f00 x=7fffffff sub= w=1 ord=2147483647 up=7fffffff split=["7fffffff"]
  ffffffff: len=1 chk=0 u8=3f u2=3f00 x=0000003f sub= w=1 ord=false up=0000003f split=["ffffffff"]
  fffffffe: len=1 chk=1 u8=3f u2=3f00 x=fffffffe sub= w=1 ord=4294967294 up=fffffffe split=["fffffffe"]
  00000061000000420001f600: len=3 chk=1 u8=6142f09f9880 u2=610042003f00 x=00000061000000420001f600 sub=00000042 w=4 ord=97 up=00000041000000420001f600 split=["00000061","00000042","0001f600"]
  000000e900003042: len=2 chk=1 u8=c3a9e38182 u2=e9004230 x=000000e900003042 sub=00003042 w=3 ord=233 up=000000c900003042 split=["000000e9","00003042"]
  chr: 00000041 0000d800 0010ffff false
== UCS-4LE ["byte4le"] UCS-4LE
41000000e900000000f60100 00d8000041000000
  000000410000: len=1 chk=0 u8=3f3f u2=3f003f00 x=410000000000003f sub=0000 w=2 ord=1090519040 up=000000413f000000 split=["00000041","0000"]
  00110000: len=1 chk=1 u8=e18480 u2=0011 x=00001100 sub= w=2 ord=4352 up=00110000 split=["00110000"]
  0000d800: len=1 chk=1 u8=3f u2=3f00 x=00d80000 sub= w=1 ord=14155776 up=0000d800 split=["0000d800"]
  80000000: len=1 chk=1 u8=c280 u2=8000 x=00000080 sub= w=1 ord=128 up=80000000 split=["80000000"]
  7fffffff: len=1 chk=1 u8=3f u2=3f00 x=ffffff7f sub= w=1 ord=4294967167 up=7fffffff split=["7fffffff"]
  ffffffff: len=1 chk=0 u8=3f u2=3f00 x=0000003f sub= w=1 ord=false up=3f000000 split=["ffffffff"]
  fffffffe: len=1 chk=1 u8=3f u2=3f00 x=feffffff sub= w=1 ord=4278190079 up=fffffffe split=["fffffffe"]
  00000061000000420001f600: len=3 chk=1 u8=3f3f3f u2=3f003f003f00 x=610000004200000000f60100 sub=00000042 w=3 ord=1627389952 up=00000061000000420001f600 split=["00000061","00000042","0001f600"]
  000000e900003042: len=2 chk=1 u8=3f3f u2=3f003f00 x=e900000042300000 sub=00003042 w=2 ord=3909091328 up=000000e900003042 split=["000000e9","00003042"]
  chr: 41000000 00d80000 ffff1000 false
BOM: 41 41 efbbbf41
UCS-4LE search: 2 0000d80000000042 1 0 false 0
UCS-4BE search: 0  false false false false
U+110000A ?A
41
UTF-32 2
