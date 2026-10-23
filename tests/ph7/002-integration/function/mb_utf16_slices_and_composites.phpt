--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Under UTF-16 every slice -- mb_substr, mb_str_split, the search family's, mb_ucfirst's tail, the trim family's, mb_strimwidth's -- is decoded and written back (the original bytes, not a case-folded copy), a call that changes nothing hands the string back, and the long substitute is spelled in UTF-16 units
--SKIPIF--
<?php if (!extension_loaded('mbstring')) die('skip mbstring required'); ?>
--FILE--
<?php
$t = function ($f) { try { return $f(); } catch (\Throwable $x) { return get_class($x) . ':' . $x->getMessage(); } };
$h = fn($v) => is_string($v) ? bin2hex($v) : var_export($v, true);
echo json_encode(array_values(array_intersect(mb_list_encodings(), ['UTF-32LE','UTF-16','UTF-16BE','UTF-16LE','UTF-8']))), "\n";
foreach (['UTF-16','UTF-16BE','UTF-16LE'] as $e) {
  $s = mb_convert_encoding("aB\u{E9}\u{1F600}c", $e, 'UTF-8');
  $bad = $e === 'UTF-16LE' ? "a\x00\x3D\xD8b\x00" : "\x00a\xD8\x3D\x00b";
  echo "== $e ", bin2hex($s), "\n";
  foreach ([$s, $bad, "\xFE\xFF\x00a\x00b", "\xFF\xFEa\x00b\x00"] as $in) {
    $n = mb_convert_encoding("b", $e === 'UTF-16' ? 'UTF-16BE' : $e, 'UTF-8');
    echo "  ", bin2hex($in), "\n";
    foreach ([[1,null],[-1,null],[-2,1],[0,-1],[1,-1],[2,2],[10,1]] as [$f,$l]) echo "   sub($f,", var_export($l,true), ")=", bin2hex(mb_substr($in,$f,$l,$e));
    echo "\n   split2=", json_encode(array_map('bin2hex', mb_str_split($in,2,$e))), " pos=", $h(mb_strpos($in,$n,0,$e)), " rpos=", $h(mb_strrpos($in,$n,0,$e)), " ipos=", $h(mb_stripos($in,$n,0,$e)), " cnt=", mb_substr_count($in,$n,$e), " strstr=", $h(mb_strstr($in,$n,false,$e)), " before=", $h(mb_strstr($in,$n,true,$e)), " rchr=", $h(mb_strrchr($in,$n,false,$e)), " istr=", $h(mb_stristr($in,$n,false,$e)), "\n";
    echo "   up=", bin2hex(mb_strtoupper($in,$e)), " title=", bin2hex(mb_convert_case($in,MB_CASE_TITLE,$e)), " ucf=", bin2hex(mb_ucfirst($in,$e)), " w=", mb_strwidth($in,$e), " imw=", bin2hex(mb_strimwidth($in,0,3,'',$e)), " imw2=", $t(fn() => bin2hex(mb_strimwidth($in,1,2,mb_convert_encoding("~", $e === 'UTF-16' ? 'UTF-16BE' : $e, 'UTF-8'),$e))), " pad=", bin2hex(mb_str_pad($in,7,$n,STR_PAD_BOTH,$e)), " trim=", bin2hex(mb_trim($in,null,$e)), " rtrim=", bin2hex(mb_rtrim($in,$n,$e)), "\n";
    echo "   ent=", bin2hex(mb_encode_numericentity($in,[0x80,0x10FFFF,0,0x1FFFFF],$e)), " u8=", bin2hex(mb_convert_encoding($in,'UTF-8',$e)), " l1=", bin2hex(mb_convert_encoding($in,'ISO-8859-1',$e)), " u32=", bin2hex(mb_convert_encoding($in,'UTF-32LE',$e)), " chk=", (int)mb_check_encoding($in,$e), " ord=", $t(fn() => var_export(mb_ord($in,$e),true)), "\n";
  }
}
mb_substitute_character("long");
echo bin2hex(mb_convert_encoding("\x00\x11\x00\x00\x00\x41", 'UTF-16LE', 'UCS-4BE')), " ", mb_convert_encoding("\xD8\x00\x00A", 'UTF-8', 'UTF-16BE'), "\n";
mb_substitute_character("none");
echo bin2hex(mb_convert_encoding("\xD8\x00\x00A\xDC", 'UTF-8', 'UTF-16BE')), "\n";
mb_internal_encoding('UTF-16'); echo mb_internal_encoding(), " ", mb_strlen("\xFE\xFF\x00A\x00B"), "\n";
--EXPECT--
["UTF-32LE","UTF-16","UTF-16BE","UTF-16LE","UTF-8"]
== UTF-16 0061004200e9d83dde000063
  0061004200e9d83dde000063
   sub(1,NULL)=004200e9d83dde000063   sub(-1,NULL)=0063   sub(-2,1)=d83dde00   sub(0,-1)=0061004200e9d83dde00   sub(1,-1)=004200e9d83dde00   sub(2,2)=00e9d83dde00   sub(10,1)=
   split2=["00610042","00e9d83dde00","0063"] pos=false rpos=false ipos=1 cnt=0 strstr=false before=false rchr=false istr=004200e9d83dde000063
   up=0041004200c9d83dde000043 title=0041006200e9d83dde000043 ucf=0041004200e9d83dde000063 w=6 imw=0061004200e9 imw2=0042007e pad=00620061004200e9d83dde0000630062 trim=0061004200e9d83dde000063 rtrim=0061004200e9d83dde000063
   ent=0061004200260023003200330033003b00260023003100320038003500310032003b0063 u8=6142c3a9f09f988063 l1=6142e93f63 u32=6100000042000000e900000000f6010063000000 chk=1 ord=97
  0061d83d0062
   sub(1,NULL)=003f0062   sub(-1,NULL)=0062   sub(-2,1)=003f   sub(0,-1)=0061003f   sub(1,-1)=003f   sub(2,2)=0062   sub(10,1)=
   split2=["0061003f","0062"] pos=2 rpos=2 ipos=2 cnt=1 strstr=0062 before=0061003f rchr=0062 istr=0062
   up=0041003f0042 title=0041003f0062 ucf=0041003f0062 w=3 imw=0061003f0062 imw2=003f0062 pad=006200620061d83d006200620062 trim=0061d83d0062 rtrim=0061003f
   ent=0061003f0062 u8=613f62 l1=613f62 u32=610000003f00000062000000 chk=0 ord=97
  feff00610062
   sub(1,NULL)=0062   sub(-1,NULL)=0062   sub(-2,1)=0061   sub(0,-1)=0061   sub(1,-1)=   sub(2,2)=   sub(10,1)=
   split2=["00610062"] pos=1 rpos=1 ipos=1 cnt=1 strstr=0062 before=0061 rchr=0062 istr=0062
   up=00410042 title=00410062 ucf=00410062 w=2 imw=feff00610062 imw2=0062 pad=00620062feff00610062006200620062 trim=feff00610062 rtrim=0061
   ent=00610062 u8=6162 l1=6162 u32=6100000062000000 chk=1 ord=97
  fffe61006200
   sub(1,NULL)=0062   sub(-1,NULL)=0062   sub(-2,1)=0061   sub(0,-1)=0061   sub(1,-1)=   sub(2,2)=   sub(10,1)=
   split2=["00610062"] pos=1 rpos=1 ipos=1 cnt=1 strstr=0062 before=0061 rchr=0062 istr=0062
   up=00410042 title=00410062 ucf=00410062 w=2 imw=fffe61006200 imw2=0062 pad=00620062fffe61006200006200620062 trim=fffe61006200 rtrim=0061
   ent=00610062 u8=6162 l1=6162 u32=6100000062000000 chk=1 ord=97
== UTF-16BE 0061004200e9d83dde000063
  0061004200e9d83dde000063
   sub(1,NULL)=004200e9d83dde000063   sub(-1,NULL)=0063   sub(-2,1)=d83dde00   sub(0,-1)=0061004200e9d83dde00   sub(1,-1)=004200e9d83dde00   sub(2,2)=00e9d83dde00   sub(10,1)=
   split2=["00610042","00e9d83dde00","0063"] pos=false rpos=false ipos=1 cnt=0 strstr=false before=false rchr=false istr=004200e9d83dde000063
   up=0041004200c9d83dde000043 title=0041006200e9d83dde000043 ucf=0041004200e9d83dde000063 w=6 imw=0061004200e9 imw2=0042007e pad=00620061004200e9d83dde0000630062 trim=0061004200e9d83dde000063 rtrim=0061004200e9d83dde000063
   ent=0061004200260023003200330033003b00260023003100320038003500310032003b0063 u8=6142c3a9f09f988063 l1=6142e93f63 u32=6100000042000000e900000000f6010063000000 chk=1 ord=97
  0061d83d0062
   sub(1,NULL)=003f0062   sub(-1,NULL)=0062   sub(-2,1)=003f   sub(0,-1)=0061003f   sub(1,-1)=003f   sub(2,2)=0062   sub(10,1)=
   split2=["0061003f","0062"] pos=2 rpos=2 ipos=2 cnt=1 strstr=0062 before=0061003f rchr=0062 istr=0062
   up=0041003f0042 title=0041003f0062 ucf=0041003f0062 w=3 imw=0061003f0062 imw2=003f0062 pad=006200620061d83d006200620062 trim=0061d83d0062 rtrim=0061003f
   ent=0061003f0062 u8=613f62 l1=613f62 u32=610000003f00000062000000 chk=0 ord=97
  feff00610062
   sub(1,NULL)=00610062   sub(-1,NULL)=0062   sub(-2,1)=0061   sub(0,-1)=feff0061   sub(1,-1)=0061   sub(2,2)=0062   sub(10,1)=
   split2=["feff0061","0062"] pos=2 rpos=2 ipos=2 cnt=1 strstr=0062 before=feff0061 rchr=0062 istr=0062
   up=feff00410042 title=feff00410062 ucf=feff00610062 w=3 imw=feff00610062 imw2=00610062 pad=00620062feff0061006200620062 trim=feff00610062 rtrim=feff0061
   ent=0026002300360035003200370039003b00610062 u8=efbbbf6162 l1=3f6162 u32=fffe00006100000062000000 chk=1 ord=65279
  fffe61006200
   sub(1,NULL)=61006200   sub(-1,NULL)=6200   sub(-2,1)=6100   sub(0,-1)=fffe6100   sub(1,-1)=6100   sub(2,2)=6200   sub(10,1)=
   split2=["fffe6100","6200"] pos=false rpos=false ipos=false cnt=0 strstr=false before=false rchr=false istr=false
   up=fffe61006200 title=fffe61006200 ucf=fffe61006200 w=5 imw=fffe6100 imw2=007e pad=00620062fffe6100620000620062 trim=fffe61006200 rtrim=fffe61006200
   ent=0026002300360035003500330034003b0026002300320034003800330032003b0026002300320035003000380038003b u8=efbfbee68480e68880 l1=3f3f3f u32=feff00000061000000620000 chk=1 ord=65534
== UTF-16LE 61004200e9003dd800de6300
  61004200e9003dd800de6300
   sub(1,NULL)=4200e9003dd800de6300   sub(-1,NULL)=6300   sub(-2,1)=3dd800de   sub(0,-1)=61004200e9003dd800de   sub(1,-1)=4200e9003dd800de   sub(2,2)=e9003dd800de   sub(10,1)=
   split2=["61004200","e9003dd800de","6300"] pos=false rpos=false ipos=1 cnt=0 strstr=false before=false rchr=false istr=4200e9003dd800de6300
   up=41004200c9003dd800de4300 title=41006200e9003dd800de4300 ucf=41004200e9003dd800de6300 w=6 imw=61004200e900 imw2=42007e00 pad=620061004200e9003dd800de63006200 trim=61004200e9003dd800de6300 rtrim=61004200e9003dd800de6300
   ent=61004200260023003200330033003b00260023003100320038003500310032003b006300 u8=6142c3a9f09f988063 l1=6142e93f63 u32=6100000042000000e900000000f6010063000000 chk=1 ord=97
  61003dd86200
   sub(1,NULL)=3f006200   sub(-1,NULL)=6200   sub(-2,1)=3f00   sub(0,-1)=61003f00   sub(1,-1)=3f00   sub(2,2)=6200   sub(10,1)=
   split2=["61003f00","6200"] pos=2 rpos=2 ipos=2 cnt=1 strstr=6200 before=61003f00 rchr=6200 istr=6200
   up=41003f004200 title=41003f006200 ucf=41003f006200 w=3 imw=61003f006200 imw2=3f006200 pad=6200620061003dd8620062006200 trim=61003dd86200 rtrim=61003f00
   ent=61003f006200 u8=613f62 l1=613f62 u32=610000003f00000062000000 chk=0 ord=97
  feff00610062
   sub(1,NULL)=00610062   sub(-1,NULL)=0062   sub(-2,1)=0061   sub(0,-1)=feff0061   sub(1,-1)=0061   sub(2,2)=0062   sub(10,1)=
   split2=["feff0061","0062"] pos=false rpos=false ipos=false cnt=0 strstr=false before=false rchr=false istr=false
   up=feff00610062 title=feff00610062 ucf=feff00610062 w=5 imw=feff0061 imw2=7e00 pad=62006200feff0061006262006200 trim=feff00610062 rtrim=feff00610062
   ent=26002300360035003500330034003b0026002300320034003800330032003b0026002300320035003000380038003b00 u8=efbfbee68480e68880 l1=3f3f3f u32=feff00000061000000620000 chk=1 ord=65534
  fffe61006200
   sub(1,NULL)=61006200   sub(-1,NULL)=6200   sub(-2,1)=6100   sub(0,-1)=fffe6100   sub(1,-1)=6100   sub(2,2)=6200   sub(10,1)=
   split2=["fffe6100","6200"] pos=2 rpos=2 ipos=2 cnt=1 strstr=6200 before=fffe6100 rchr=6200 istr=6200
   up=fffe41004200 title=fffe41006200 ucf=fffe61006200 w=3 imw=fffe61006200 imw2=61006200 pad=62006200fffe6100620062006200 trim=fffe61006200 rtrim=fffe6100
   ent=26002300360035003200370039003b0061006200 u8=efbbbf6162 l1=3f6162 u32=fffe00006100000062000000 chk=1 ord=65279
55002b003100310030003000300030003f00 ?A
41
UTF-16 2
