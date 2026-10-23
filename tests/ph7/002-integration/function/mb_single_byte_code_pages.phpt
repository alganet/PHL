--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php's single-byte code pages -- ISO-8859-2 to -16, Windows-1251 and -1254, CP866, CP850, KOI8-R, KOI8-U, ArmSCII-8 -- with their names, every byte decoded (an undefined one an error character), written back, cased, measured and counted, detected by their undefined bytes, and named as the mail charset of the languages that use them
--SKIPIF--
<?php if (!extension_loaded('mbstring')) die('skip mbstring required'); ?>
--FILE--
<?php
$names = ['Windows-1254','ISO-8859-2','ISO-8859-3','ISO-8859-4','ISO-8859-5','ISO-8859-6','ISO-8859-7','ISO-8859-8','ISO-8859-9','ISO-8859-10','ISO-8859-13','ISO-8859-14','ISO-8859-15','ISO-8859-16','Windows-1251','CP866','KOI8-R','KOI8-U','ArmSCII-8','CP850'];
echo json_encode(array_values(array_intersect(mb_list_encodings(), array_merge($names, ['Windows-1252','ISO-8859-1','SJIS'])))), "\n";
$all = ''; for ($b = 0; $b < 256; $b++) $all .= chr($b);
foreach ($names as $e) {
  echo "== $e ", json_encode(mb_encoding_aliases($e)), " ", mb_preferred_mime_name($e), "\n";
  $u = mb_convert_encoding($all, 'UTF-8', $e);
  echo "  dec=", md5($u), " chk=", (int)mb_check_encoding($all, $e), " len=", mb_strlen($all, $e), " up=", md5(mb_strtoupper($all, $e)), " lo=", md5(mb_strtolower($all, $e)), " back=", md5(mb_convert_encoding($u, $e, 'UTF-8')), " w=", mb_strwidth($all, $e), "\n";
  $ords = []; for ($b = 128; $b < 256; $b++) { $o = mb_ord(chr($b), $e); $ords[] = $o === false ? 'F' : dechex($o); } echo "  ords=", md5(implode(',', $ords)), "\n";
  echo "  chr:"; foreach ([0x41, 0xE9, 0x416, 0x20AC, 0x3B1, 0x5D0, 0x627, 0x531, 0x2550, 0x1E9E] as $cp) { $r = mb_chr($cp, $e); echo " ", $r === false ? 'F' : bin2hex($r); } echo "\n";
  echo "  enc=", bin2hex(mb_convert_encoding("A\u{E9}\u{416}\u{20AC}\u{3B1}\u{5D0}\u{627}\u{531}\u{2550}\u{1E9E}", $e, 'UTF-8')), "\n";
}
var_dump(mb_detect_encoding("\xC1\xE9", ["ISO-8859-2","UTF-8"]), mb_detect_encoding("\xC1\xE9", ["KOI8-R","ISO-8859-5"]), mb_detect_encoding("abc", "CP866"), mb_detect_encoding("\x81", ["Windows-1254","Windows-1251"]), mb_detect_encoding("\xA1", ["ISO-8859-6","ISO-8859-7","ISO-8859-8"], true));
foreach (["German","Russian","Ukrainian","Armenian","Turkish","neutral"] as $l) { mb_language($l); echo $l, " ", mb_encode_mimeheader("\u{E9}\u{432}x"), " ", mb_encode_mimeheader("\u{416}\u{44B}"), "\n"; }
--EXPECT--
["SJIS","Windows-1252","Windows-1254","ISO-8859-1","ISO-8859-2","ISO-8859-3","ISO-8859-4","ISO-8859-5","ISO-8859-6","ISO-8859-7","ISO-8859-8","ISO-8859-9","ISO-8859-10","ISO-8859-13","ISO-8859-14","ISO-8859-15","ISO-8859-16","Windows-1251","CP866","KOI8-R","KOI8-U","ArmSCII-8","CP850"]
== Windows-1254 ["CP1254","CP-1254","WINDOWS-1254"] Windows-1254
  dec=6d697d7f93947b9dad0ee1698c2fa351 chk=0 len=256 up=324952e4caecd397012e1746c3a93f13 lo=4c01107bf99a34cf20383d72cc84bc38 back=4d079dc83c02554acd8e9d247c1e274a w=256
  ords=501aa79b1b8c7f433bc53bc1c559c732
  chr: 41 e9 F 80 F F F F F F
  enc=41e93f803f3f3f3f3f3f
== ISO-8859-2 ["ISO8859-2","latin2"] ISO-8859-2
  dec=0eea505b4c8a5a920f9ba9eabf5a02c7 chk=1 len=256 up=094ac46ec3b796a3f89675e12b582015 lo=7a277b18d95fed8fa362dc66d83e1103 back=e2c865db4162bed963bfaa9ef6ac18f0 w=256
  ords=6f236dc0a182241ea33920273bc05182
  chr: 41 e9 F F F F F F F F
  enc=41e93f3f3f3f3f3f3f3f
== ISO-8859-3 ["ISO8859-3","latin3"] ISO-8859-3
  dec=443dbc9ad0294b27640052f68cb91da6 chk=0 len=256 up=253751c0ab71efc3ae4415b1982b3805 lo=a4516c6d69c1eecbed4c7eaa613f3420 back=98d7d2ab0c380c08a98be4de0110bcda w=256
  ords=715e426704309904cb9dc9e3221f2af1
  chr: 41 e9 F F F F F F F F
  enc=41e93f3f3f3f3f3f3f3f
== ISO-8859-4 ["ISO8859-4","latin4"] ISO-8859-4
  dec=817fb72a703f629a00ea3f595b9644c0 chk=1 len=256 up=6f6420e1afc4c0c6a7dc2e5a7d93693e lo=0cb267195ffdde97bd5119318cd9e289 back=e2c865db4162bed963bfaa9ef6ac18f0 w=256
  ords=ff7b338ce3c6f0f37839aa0829a209c9
  chr: 41 e9 F F F F F F F F
  enc=41e93f3f3f3f3f3f3f3f
== ISO-8859-5 ["ISO8859-5","cyrillic"] ISO-8859-5
  dec=72f769b843723a37bc59b48590dc9084 chk=1 len=256 up=38b9aade96374893a1bcd5d5ac1465bb lo=c4c3157d55e6f57d2056fb280a2e5066 back=e2c865db4162bed963bfaa9ef6ac18f0 w=256
  ords=3b29fe0a6ad79eb3633f026818d8320b
  chr: 41 F b6 F F F F F F F
  enc=413fb63f3f3f3f3f3f3f
== ISO-8859-6 ["ISO8859-6","arabic"] ISO-8859-6
  dec=3cfac26b21fa70d84a84d3c090ea52b0 chk=0 len=256 up=44070a6c43ed5694126424d88d414b76 lo=3f1cdb31fd9aca94c7fe9b1fe9bd749f back=cac5ab2580a2e9287dbe58f854693f4b w=256
  ords=c436e39939457f1af959a2613894b9ff
  chr: 41 F F F F F c7 F F F
  enc=413f3f3f3f3fc73f3f3f
== ISO-8859-7 ["ISO8859-7","greek"] ISO-8859-7
  dec=23562c95f00135937435a5d91dd96ee6 chk=0 len=256 up=27b3ca895f45c4d2c3f2c6fdda542b18 lo=c644afcd63cdd1d5765e275a8f67ad4a back=6af6606fd1e0903040b633ab29b28493 w=256
  ords=02ef94df42d00befcd8bea789d5fbeaa
  chr: 41 F F a4 e1 F F F F F
  enc=413f3fa4e13f3f3f3f3f
== ISO-8859-8 ["ISO8859-8","hebrew"] ISO-8859-8
  dec=712fbce984f6a058c263ad6a329b7d3e chk=0 len=256 up=e4f7be083a01d7edf4296dbe0aa0d9e6 lo=a449513ce610543185878d44022df47f back=670d7b75367b6d92506fd6ccef788db2 w=256
  ords=b28d402a39639690dcc7d4dbf557b859
  chr: 41 F F F F e0 F F F F
  enc=413f3f3f3fe03f3f3f3f
== ISO-8859-9 ["ISO8859-9","latin5"] ISO-8859-9
  dec=8dfba79ca7581d6d7239c653bf962a58 chk=1 len=256 up=ea496092d8ac5b48b4ff23dd3c505aea lo=851b53190b6ede6a64be20ab84c31964 back=e2c865db4162bed963bfaa9ef6ac18f0 w=256
  ords=a4759f3e01a33c644e49de7edfcc118d
  chr: 41 e9 F F F F F F F F
  enc=41e93f3f3f3f3f3f3f3f
== ISO-8859-10 ["ISO8859-10","latin6"] ISO-8859-10
  dec=e88244e01832cf2fd96d0b7dfb640532 chk=1 len=256 up=f2e5c8f12e5c1fa14fac602f74c2b795 lo=ec16011ae3fcb0707a0e5332acb35f9a back=e2c865db4162bed963bfaa9ef6ac18f0 w=256
  ords=a767d5b87d7085582da06247657d4b6e
  chr: 41 e9 F F F F F F F F
  enc=41e93f3f3f3f3f3f3f3f
== ISO-8859-13 ["ISO8859-13"] ISO-8859-13
  dec=3aca836bec33fd83db2f27d35b30507d chk=1 len=256 up=a25d4633ce9b5fcea8a22cd258fa37ab lo=78a8e9549724b041d1e1c38a30837630 back=e2c865db4162bed963bfaa9ef6ac18f0 w=256
  ords=af89e2afdf26f67a1c97586b15d629ba
  chr: 41 e9 F F F F F F F F
  enc=41e93f3f3f3f3f3f3f3f
== ISO-8859-14 ["ISO8859-14","latin8"] ISO-8859-14
  dec=c8eccdb193fa477ba894053d9a303d22 chk=1 len=256 up=7c8cd799ecf7ef6896f647d3a9558786 lo=afeae1fc9aea77fc595b84fceb3440eb back=e2c865db4162bed963bfaa9ef6ac18f0 w=256
  ords=c346dcbb3dd0adb45a40309044182305
  chr: 41 e9 F F F F F F F F
  enc=41e93f3f3f3f3f3f3f3f
== ISO-8859-15 ["ISO8859-15"] ISO-8859-15
  dec=49cb09b0e41ee28870b0bcd0410b6315 chk=1 len=256 up=b169518c080f276c5e95ea5dbc7ef0ef lo=671f45aeab1b5853020116497cacbb71 back=e2c865db4162bed963bfaa9ef6ac18f0 w=256
  ords=14567861b37033474d43cc3335735f28
  chr: 41 e9 F a4 F F F F F F
  enc=41e93fa43f3f3f3f3f3f
== ISO-8859-16 ["ISO8859-16"] ISO-8859-16
  dec=9aa1668326a1aa69ca8a2b65778c9984 chk=1 len=256 up=2fc959ff66712ddc7f94bf60dac6e05b lo=ecb94f0416f62523eba3615ec627c305 back=e2c865db4162bed963bfaa9ef6ac18f0 w=256
  ords=7e79900bd1f28e6680139c392a027069
  chr: 41 e9 F a4 F F F F F F
  enc=41e93fa43f3f3f3f3f3f
== Windows-1251 ["CP1251","CP-1251","WINDOWS-1251"] Windows-1251
  dec=3f22118b9ac8b936a3975970d4c69309 chk=0 len=256 up=656b45eac1e59ceb18c047853043653c lo=35b07d1914f76d4692cdc48a36ff0f99 back=a36149b18fd372c61b288d3d994578f1 w=256
  ords=ecb285cb8b9662943a7dc4267f14fd18
  chr: 41 F c6 88 F F F F F F
  enc=413fc6883f3f3f3f3f3f
== CP866 ["CP-866","IBM866","IBM-866"] CP866
  dec=760caeed528b6f414ca372aa8d1acb36 chk=1 len=256 up=11ae74a88dd20d468b7a061d7f94aaff lo=d0aec97817e57c95454670aae77aeeda back=e2c865db4162bed963bfaa9ef6ac18f0 w=256
  ords=849547cb5eb9a133fb01e6936a8b914e
  chr: 41 F 86 F F F F F cd F
  enc=413f863f3f3f3f3fcd3f
== KOI8-R ["KOI8R"] KOI8-R
  dec=25b098d05133bfe5c9af089fb468e6e7 chk=1 len=256 up=9d5f8066081cb793eb3e64e3adb97394 lo=4df59726495495ce3e749cb4b6573a9d back=e2c865db4162bed963bfaa9ef6ac18f0 w=256
  ords=dfa6cbeb7774ad90df349e8cc06883b2
  chr: 41 F f6 F F F F F a0 F
  enc=413ff63f3f3f3f3fa03f
== KOI8-U ["KOI8U"] KOI8-U
  dec=7021d1de3a6b7f5a7c8175700caa1505 chk=1 len=256 up=1ab16489f11d36956cfece2460a7e485 lo=88fc29d2f8a353f58a950a77e069d951 back=e2c865db4162bed963bfaa9ef6ac18f0 w=256
  ords=7c33b9efe5673ca997e9ddbdf1ae068b
  chr: 41 F f6 F F F F F a0 F
  enc=413ff63f3f3f3f3fa03f
== ArmSCII-8 ["ArmSCII8","ARMSCII-8","ARMSCII8"] ArmSCII-8
  dec=e0125c569d243bf8b1d50c9ce1a64f03 chk=0 len=256 up=4cd15b1567fc5c827cf2a4c68f3c565c lo=0575fde81f087e55b3ed42d7dc110a10 back=e77d8d38b8700b258eae544ec31477d4 w=256
  ords=4260fab20db73a7404f66ff8d65aeef9
  chr: 41 F F F F F F b2 F F
  enc=413f3f3f3f3f3fb23f3f
== CP850 ["CP-850","IBM850","IBM-850"] CP850
  dec=5d48262db972100127e25950c0885b12 chk=1 len=256 up=4c4fd039cb8f15f7fe86ba84f48c45be lo=5863353e9e8c9d79acbe8fc43be14715 back=e2c865db4162bed963bfaa9ef6ac18f0 w=256
  ords=9c40e1a883daba00136dc20551ec0260
  chr: 41 82 F F F F F F cd F
  enc=41823f3f3f3f3f3fcd3f
string(10) "ISO-8859-2"
string(6) "KOI8-R"
string(5) "CP866"
string(12) "Windows-1251"
string(10) "ISO-8859-7"
German =?ISO-8859-15?Q?=E9=3Fx?= =?ISO-8859-15?Q?=3F=3F?=
Russian =?KOI8-R?Q?=3F=D7x?= =?KOI8-R?Q?=F6=D9?=
Ukrainian =?KOI8-U?Q?=3F=D7x?= =?KOI8-U?Q?=F6=D9?=
Armenian =?ArmSCII-8?Q?=3F=3Fx?= =?ArmSCII-8?Q?=3F=3F?=
Turkish =?ISO-8859-9?Q?=E9=3Fx?= =?ISO-8859-9?Q?=3F=3F?=
neutral =?UTF-8?B?w6nQsng=?= =?UTF-8?B?0JbRiw==?=
