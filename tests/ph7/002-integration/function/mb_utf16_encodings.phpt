--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
UTF-16, UTF-16BE and UTF-16LE: a surrogate out of a pair is one error unit and an odd trailing byte another, a code point past U+FFFF is written as its pair and a lone surrogate as its unit, the plain name reads a byte-order mark wherever it decodes (mb_strlen() included), and a slice is decoded and written back
--SKIPIF--
<?php if (!extension_loaded('mbstring')) die('skip mbstring required'); ?>
--FILE--
<?php
foreach (['UTF-16','UTF-16BE','UTF-16LE'] as $e) {
  echo "== $e ", json_encode(mb_encoding_aliases($e)), " ", mb_preferred_mime_name($e), "\n";
  echo bin2hex(mb_convert_encoding("A\u{E9}\u{1F600}", $e, 'UTF-8')), " ", bin2hex(mb_convert_encoding("\xD8\x00\x00A\xDC\x00", $e, 'UCS-2BE')), " ", bin2hex(mb_convert_encoding("\x00\x01\xF6\x00\x00\x11\x00\x00", $e, 'UCS-4BE')), "\n";
  foreach (["\x00A", "\x00A\x00", "\xD8\x3D\xDE\x00", "\xD8\x3D", "\xD8\x3D\x00A", "\xDE\x00\x00A", "\xD8\x3D\xD8\x3D\xDE\x00", "\xFE\xFF\x00A", "\xFF\xFE\x41\x00", "\x3D\xD8\x00\xDE", "\xD8\x3D\xDE"] as $in) {
    $ord = (function () use ($in, $e) { try { return var_export(mb_ord($in, $e), true); } catch (ValueError $x) { return 'VE'; } })();
    echo "  ", bin2hex($in), ": len=", mb_strlen($in, $e), " chk=", (int)mb_check_encoding($in, $e), " u8=", bin2hex(mb_convert_encoding($in, 'UTF-8', $e)), " sub1=", bin2hex(mb_substr($in, 1, 1, $e)), " sub0=", bin2hex(mb_substr($in, 0, 1, $e)), " w=", mb_strwidth($in, $e), " ord=", $ord, " up=", bin2hex(mb_strtoupper($in, $e)), " split=", json_encode(array_map('bin2hex', mb_str_split($in, 1, $e))), " cut=", bin2hex(mb_strcut($in, 1, 2, $e)), " pos=", var_export(mb_strpos($in, "\x00A", 0, $e), true), " scrub=", bin2hex(mb_scrub($in, $e)), "\n";
  }
  echo "  chr:"; foreach ([0x41, 0xD800, 0xFFFF, 0x1F600, 0x10FFFF] as $cp) { $r = mb_chr($cp, $e); echo " ", $r === false ? 'false' : bin2hex($r); } echo "\n";
}
--EXPECT--
== UTF-16 ["utf16"] UTF-16
004100e9d83dde00 d8000041dc00 d83dde00003f
  0041: len=1 chk=1 u8=41 sub1= sub0=0041 w=1 ord=65 up=0041 split=["0041"] cut= pos=0 scrub=0041
  004100: len=2 chk=0 u8=413f sub1=003f sub0=0041 w=2 ord=65 up=0041003f split=["0041","003f"] cut=0041 pos=0 scrub=0041003f
  d83dde00: len=1 chk=1 u8=f09f9880 sub1= sub0=d83dde00 w=2 ord=128512 up=d83dde00 split=["d83dde00"] cut= pos=false scrub=d83dde00
  d83d: len=1 chk=0 u8=3f sub1= sub0=003f w=1 ord=false up=003f split=["003f"] cut= pos=false scrub=003f
  d83d0041: len=2 chk=0 u8=3f41 sub1=0041 sub0=003f w=2 ord=false up=003f0041 split=["003f","0041"] cut= pos=1 scrub=003f0041
  de000041: len=2 chk=0 u8=3f41 sub1=0041 sub0=003f w=2 ord=false up=003f0041 split=["003f","0041"] cut=de00 pos=1 scrub=003f0041
  d83dd83dde00: len=2 chk=0 u8=3ff09f9880 sub1=d83dde00 sub0=003f w=3 ord=false up=003fd83dde00 split=["003f","d83dde00"] cut= pos=false scrub=003fd83dde00
  feff0041: len=1 chk=1 u8=41 sub1= sub0=0041 w=1 ord=65 up=0041 split=["0041"] cut=0041 pos=0 scrub=0041
  fffe4100: len=1 chk=1 u8=41 sub1= sub0=0041 w=1 ord=65 up=0041 split=["0041"] cut=4100 pos=0 scrub=0041
  3dd800de: len=2 chk=1 u8=e3b798c39e sub1=00de sub0=3dd8 w=3 ord=15832 up=3dd800de split=["3dd8","00de"] cut=3dd8 pos=false scrub=3dd800de
  d83dde: len=2 chk=0 u8=3f3f sub1=003f sub0=003f w=2 ord=false up=003f003f split=["003f","003f"] cut= pos=false scrub=003f003f
  chr: 0041 d800 ffff d83dde00 dbffdfff
== UTF-16BE [] UTF-16BE
004100e9d83dde00 d8000041dc00 d83dde00003f
  0041: len=1 chk=1 u8=41 sub1= sub0=0041 w=1 ord=65 up=0041 split=["0041"] cut= pos=0 scrub=0041
  004100: len=2 chk=0 u8=413f sub1=003f sub0=0041 w=2 ord=65 up=0041003f split=["0041","003f"] cut=0041 pos=0 scrub=0041003f
  d83dde00: len=1 chk=1 u8=f09f9880 sub1= sub0=d83dde00 w=2 ord=128512 up=d83dde00 split=["d83dde00"] cut= pos=false scrub=d83dde00
  d83d: len=1 chk=0 u8=3f sub1= sub0=003f w=1 ord=false up=003f split=["003f"] cut= pos=false scrub=003f
  d83d0041: len=2 chk=0 u8=3f41 sub1=0041 sub0=003f w=2 ord=false up=003f0041 split=["003f","0041"] cut= pos=1 scrub=003f0041
  de000041: len=2 chk=0 u8=3f41 sub1=0041 sub0=003f w=2 ord=false up=003f0041 split=["003f","0041"] cut=de00 pos=1 scrub=003f0041
  d83dd83dde00: len=2 chk=0 u8=3ff09f9880 sub1=d83dde00 sub0=003f w=3 ord=false up=003fd83dde00 split=["003f","d83dde00"] cut= pos=false scrub=003fd83dde00
  feff0041: len=2 chk=1 u8=efbbbf41 sub1=0041 sub0=feff w=2 ord=65279 up=feff0041 split=["feff","0041"] cut=feff pos=1 scrub=feff0041
  fffe4100: len=2 chk=1 u8=efbfbee48480 sub1=4100 sub0=fffe w=3 ord=65534 up=fffe4100 split=["fffe","4100"] cut=fffe pos=false scrub=fffe4100
  3dd800de: len=2 chk=1 u8=e3b798c39e sub1=00de sub0=3dd8 w=3 ord=15832 up=3dd800de split=["3dd8","00de"] cut=3dd8 pos=false scrub=3dd800de
  d83dde: len=2 chk=0 u8=3f3f sub1=003f sub0=003f w=2 ord=false up=003f003f split=["003f","003f"] cut= pos=false scrub=003f003f
  chr: 0041 d800 ffff d83dde00 dbffdfff
== UTF-16LE [] UTF-16LE
4100e9003dd800de 00d8410000dc 3dd800de3f00
  0041: len=1 chk=1 u8=e48480 sub1= sub0=0041 w=2 ord=16640 up=0041 split=["0041"] cut= pos=0 scrub=0041
  004100: len=2 chk=0 u8=e484803f sub1=3f00 sub0=0041 w=3 ord=16640 up=00413f00 split=["0041","3f00"] cut=0041 pos=0 scrub=00413f00
  d83dde00: len=2 chk=1 u8=e3b798c39e sub1=de00 sub0=d83d w=3 ord=15832 up=d83dde00 split=["d83d","de00"] cut=d83d pos=false scrub=d83dde00
  d83d: len=1 chk=1 u8=e3b798 sub1= sub0=d83d w=2 ord=15832 up=d83d split=["d83d"] cut= pos=false scrub=d83d
  d83d0041: len=2 chk=1 u8=e3b798e48480 sub1=0041 sub0=d83d w=4 ord=15832 up=d83d0041 split=["d83d","0041"] cut=d83d pos=1 scrub=d83d0041
  de000041: len=2 chk=1 u8=c39ee48480 sub1=0041 sub0=de00 w=3 ord=222 up=de000041 split=["de00","0041"] cut=de00 pos=1 scrub=de000041
  d83dd83dde00: len=3 chk=1 u8=e3b798e3b798c39e sub1=d83d sub0=d83d w=5 ord=15832 up=d83dd83dde00 split=["d83d","d83d","de00"] cut=d83d pos=false scrub=d83dd83dde00
  feff0041: len=2 chk=1 u8=efbfbee48480 sub1=0041 sub0=feff w=3 ord=65534 up=feff0041 split=["feff","0041"] cut=feff pos=1 scrub=feff0041
  fffe4100: len=2 chk=1 u8=efbbbf41 sub1=4100 sub0=fffe w=2 ord=65279 up=fffe4100 split=["fffe","4100"] cut=fffe pos=false scrub=fffe4100
  3dd800de: len=1 chk=1 u8=f09f9880 sub1= sub0=3dd800de w=2 ord=128512 up=3dd800de split=["3dd800de"] cut= pos=false scrub=3dd800de
  d83dde: len=2 chk=0 u8=e3b7983f sub1=3f00 sub0=d83d w=3 ord=15832 up=d83d3f00 split=["d83d","3f00"] cut=d83d pos=false scrub=d83d3f00
  chr: 4100 00d8 ffff 3dd800de ffdbffdf
