--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Under the plain UCS-2, UTF-32 and UCS-4 names a leading byte-order mark is consumed wherever the whole string is decoded (case mapping, scrub, check, width, mb_ord, numeric entities, search positions) and the plain name writes big-endian; a search's slice cuts the raw string at the position it found, mark and all; a mark later in the string is a character
--SKIPIF--
<?php if (!extension_loaded('mbstring')) die('skip mbstring required'); ?>
--FILE--
<?php
$cases = ['UCS-2' => ["\xFF\xFE\x61\x00\x62\x00", "\xFE\xFF\x00\x61\x00\x62", "\xFF\xFE", "\xFE\xFF\x00\x61\xFF\xFE\x00\x62", "\xFF\xFE\x61"],
          'UTF-32' => ["\xFF\xFE\x00\x00\x61\x00\x00\x00", "\x00\x00\xFE\xFF\x00\x00\x00\x61", "\xFF\xFE\x00\x00"],
          'UCS-4' => ["\xFF\xFE\x00\x00\x61\x00\x00\x00\x62\x00\x00\x00"]];
foreach ($cases as $e => $list) foreach ($list as $in) {
  $nb = $e === 'UCS-2' ? "\x00\x62" : "\x00\x00\x00\x62";
  echo $e, " ", bin2hex($in), "\n";
  echo "  up=", bin2hex(mb_strtoupper($in, $e)), " lo=", bin2hex(mb_strtolower($in, $e)), " title=", bin2hex(mb_convert_case($in, MB_CASE_TITLE, $e)), " fold=", bin2hex(mb_convert_case($in, MB_CASE_FOLD, $e)), "\n";
  echo "  pos=", var_export(mb_strpos($in, $nb, 0, $e), true), " rpos=", var_export(mb_strrpos($in, $nb, 0, $e), true), " ipos=", var_export(mb_stripos($in, $nb, 0, $e), true), " cnt=", mb_substr_count($in, $nb, $e), " strstr=", bin2hex((string)mb_strstr($in, $nb, false, $e)), " before=", bin2hex((string)mb_strstr($in, $nb, true, $e)), " rchr=", bin2hex((string)mb_strrchr($in, $nb, false, $e)), "\n";
  $ord = (function () use ($in, $e) { try { return var_export(mb_ord($in, $e), true); } catch (ValueError $x) { return $x->getMessage(); } })();
  echo "  w=", mb_strwidth($in, $e), " ord=", $ord, " scrub=", bin2hex(mb_scrub($in, $e)), " chk=", (int)mb_check_encoding($in, $e), " ent=", bin2hex(mb_encode_numericentity($in, [0x60, 0x7F, 0, 0xFF], $e)), " dent=", bin2hex(mb_decode_numericentity($in, [0x60, 0x7F, 0, 0xFF], $e)), " u8=", bin2hex(mb_convert_encoding($in, 'UTF-8', $e)), " same=", bin2hex(mb_convert_encoding($in, $e, $e)), "\n";
}
--EXPECT--
UCS-2 fffe61006200
  up=00410042 lo=00610062 title=00410062 fold=00610062
  pos=1 rpos=1 ipos=1 cnt=1 strstr=61006200 before=fffe rchr=61006200
  w=2 ord=97 scrub=00610062 chk=1 ent=0026002300390037003b0026002300390038003b dent=00610062 u8=6162 same=00610062
UCS-2 feff00610062
  up=00410042 lo=00610062 title=00410062 fold=00610062
  pos=1 rpos=1 ipos=1 cnt=1 strstr=00610062 before=feff rchr=00610062
  w=2 ord=97 scrub=00610062 chk=1 ent=0026002300390037003b0026002300390038003b dent=00610062 u8=6162 same=00610062
UCS-2 fffe
  up= lo= title= fold=
  pos=false rpos=false ipos=false cnt=0 strstr= before= rchr=
  w=0 ord=false scrub= chk=1 ent= dent= u8= same=
UCS-2 feff0061fffe0062
  up=0041fffe0042 lo=0061fffe0062 title=0041fffe0042 fold=0061fffe0062
  pos=2 rpos=2 ipos=2 cnt=1 strstr=fffe0062 before=feff0061 rchr=fffe0062
  w=3 ord=97 scrub=0061fffe0062 chk=1 ent=0026002300390037003bfffe0026002300390038003b dent=0061fffe0062 u8=61efbfbe62 same=0061fffe0062
UCS-2 fffe61
  up=003f lo=003f title=003f fold=003f
  pos=false rpos=false ipos=false cnt=0 strstr= before= rchr=
  w=1 ord=false scrub=003f chk=0 ent=003f dent=003f u8=3f same=003f
UTF-32 fffe000061000000
  up=00000041 lo=00000061 title=00000041 fold=00000061
  pos=false rpos=false ipos=false cnt=0 strstr= before= rchr=
  w=1 ord=97 scrub=00000061 chk=1 ent=000000260000002300000039000000370000003b dent=00000061 u8=61 same=00000061
UTF-32 0000feff00000061
  up=00000041 lo=00000061 title=00000041 fold=00000061
  pos=false rpos=false ipos=false cnt=0 strstr= before= rchr=
  w=1 ord=97 scrub=00000061 chk=1 ent=000000260000002300000039000000370000003b dent=00000061 u8=61 same=00000061
UTF-32 fffe0000
  up= lo= title= fold=
  pos=false rpos=false ipos=false cnt=0 strstr= before= rchr=
  w=0 ord=false scrub= chk=1 ent= dent= u8= same=
UCS-4 fffe00006100000062000000
  up=0000004100000042 lo=0000006100000062 title=0000004100000062 fold=0000006100000062
  pos=1 rpos=1 ipos=1 cnt=1 strstr=6100000062000000 before=fffe0000 rchr=6100000062000000
  w=2 ord=97 scrub=0000006100000062 chk=1 ent=000000260000002300000039000000370000003b000000260000002300000039000000380000003b dent=0000006100000062 u8=6162 same=0000006100000062
