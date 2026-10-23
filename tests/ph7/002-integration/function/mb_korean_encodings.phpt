--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
EUC-KR and UHC: every lead/trail pair decoded as php decodes it (a character, one error for both bytes, or an error for the lead alone), every BMP code point encoded, and the two used by the string functions, mb_ord/mb_chr, detection and the list
--SKIPIF--
<?php if (!extension_loaded('mbstring')) die('skip mbstring required'); if (!in_array('UHC', mb_list_encodings())) die('skip a build without the East Asian tables'); ?>
--FILE--
<?php
foreach (['EUC-KR', 'UHC'] as $e) {
  echo "== $e ", json_encode(mb_encoding_aliases($e)), " ", mb_preferred_mime_name($e), "\n";
  $all = ''; $n = 0; for ($l = 0x80; $l <= 0xFF; $l++) for ($t = 0; $t <= 0xFF; $t++) { $p = chr($l) . chr($t); $all .= $p . "\x0A"; }
  echo "  dec=", md5(mb_convert_encoding($all, 'UTF-8', $e)), " len=", mb_strlen($all, $e), " chk=", (int)mb_check_encoding($all, $e), " scrub=", md5(mb_scrub($all, $e)), " w=", mb_strwidth($all, $e), " up=", md5(mb_strtoupper($all, $e)), "\n";
  $u = ''; for ($cp = 0x80; $cp < 0x10000; $cp++) if ($cp < 0xD800 || $cp > 0xDFFF) $u .= mb_chr($cp, 'UTF-8');
  echo "  enc=", md5(mb_convert_encoding($u, $e, 'UTF-8')), "\n";
  $s = mb_convert_encoding("한국어 테스트 가나다 \u{AC02}", $e, 'UTF-8');
  echo "  ", bin2hex($s), " ", mb_strlen($s, $e), " ", bin2hex(mb_substr($s, 2, 3, $e)), " ", var_export(mb_strpos($s, mb_convert_encoding("테", $e, 'UTF-8'), 0, $e), true), " ", json_encode(array_map('bin2hex', mb_str_split($s, 4, $e))), " ", bin2hex(mb_strcut($s, 1, 5, $e)), " ", var_export(mb_ord($s, $e), true), " ", bin2hex(mb_chr(0xD55C, $e)), " ", var_export(mb_chr(0xAC02, $e), true), "\n";
}
var_dump(mb_detect_encoding("\xC7\xD1\xB1\xB9", ['EUC-KR', 'UTF-8']), mb_detect_encoding("\x81\x41", ['EUC-KR', 'UHC']), mb_detect_encoding("\xB0\xA1", ['UTF-8', 'UHC', 'EUC-KR']));
echo json_encode(array_values(array_intersect(mb_list_encodings(), ['ISO-8859-16', 'EUC-KR', 'UHC', 'Windows-1251']))), "\n";
--EXPECT--
== EUC-KR ["EUC_KR","eucKR","x-euc-kr"] EUC-KR
  dec=2461e05362a133c5e9581a0c4a13d5ce len=72049 chk=0 scrub=0fe03c9166bbdbb44ca82b475ad65c9d w=79805 up=ab349461aa5132d125bb5b26ad86415d
  enc=9ed58a19d68cc66d35386c70b7f3fe53
  c7d1b1b9beee20c5d7bdbac6ae20b0a1b3aab4d9203f 13 beee20c5d7 4 ["c7d1b1b9beee20","c5d7bdbac6ae20","b0a1b3aab4d920","3f"] c7d1b1b9 54620 c7d1 false
== UHC ["CP949"] UHC
  dec=bfec482aa9752da69106fcc31e761ca9 len=65994 chk=0 scrub=ec078b61f3c7cc8654ba37962304c192 w=82572 up=33e9eca364bec6f7a3ef4868b058166e
  enc=8cf5d69eeb87ced30746b6bfe5d8ffe5
  c7d1b1b9beee20c5d7bdbac6ae20b0a1b3aab4d9208141 13 beee20c5d7 4 ["c7d1b1b9beee20","c5d7bdbac6ae20","b0a1b3aab4d920","8141"] c7d1b1b9 54620 c7d1 '�A'
string(6) "EUC-KR"
string(3) "UHC"
string(3) "UHC"
["ISO-8859-16","EUC-KR","UHC","Windows-1251"]
