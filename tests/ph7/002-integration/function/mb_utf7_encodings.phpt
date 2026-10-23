--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
UTF-7 and UTF7-IMAP: what is written directly and what joins a base64 run, when a run closes with '-', the escapes for the shift characters, and the error characters a malformed run decodes to
--SKIPIF--
<?php if (!extension_loaded('mbstring')) die('skip mbstring required'); ?>
--FILE--
<?php
foreach (['UTF-7','UTF7-IMAP'] as $e) {
  echo "== $e ", json_encode(mb_encoding_aliases($e)), " ", mb_preferred_mime_name($e), "\n";
  foreach (["Hi Mom -\u{263A}-!", "A\u{2262}\u{391}.", "\u{65E5}\u{672C}\u{8A9E}", "~\\&+", "a&b", "&", "\u{1F600}", "x\u{E9}y\u{E9}\u{E9}z", "", "-", "+-", "a+b", "\u{E9}-", "\u{E9}a"] as $u) {
    $s = mb_convert_encoding($u, $e, 'UTF-8');
    echo "  ", bin2hex($u), " -> ", $s, " -> ", bin2hex(mb_convert_encoding($s, 'UTF-8', $e)), " len=", mb_strlen($s, $e), " chk=", (int)mb_check_encoding($s, $e), "\n";
  }
  foreach (["+AGEAYgBj-", "+AGE-", "+AGE", "+AG-", "+-", "+", "&AGE-", "&-", "&", "&AGEAYgBj-", "+2D3eAA-", "+2D3-", "\xC3\xA9", "a~b", "A&B", "+ZeVnLIqe", "+ZeVnLIqe-x", "&ZeVnLIqe-", "&ZeVnLIqe", "+!"] as $in) {
    echo "  dec ", $in, ": u8=", bin2hex(mb_convert_encoding($in, 'UTF-8', $e)), " len=", mb_strlen($in, $e), " chk=", (int)mb_check_encoding($in, $e), " sub1=", mb_substr($in, 1, 1, $e), " up=", mb_strtoupper($in, $e), "\n";
  }
}
--EXPECTF--
== UTF-7 ["utf7"] UTF-7
  4869204d6f6d202de298ba2d21 -> Hi Mom -+Jjo--+ACE- -> 4869204d6f6d202de298ba2d21 len=11 chk=1
  41e289a2ce912e -> A+ImIDkQ. -> 41e289a2ce912e len=4 chk=1
  e697a5e69cace8aa9e -> +ZeVnLIqe- -> e697a5e69cace8aa9e len=3 chk=1
  7e5c262b -> +AH4AXAAmACs- -> 7e5c262b len=4 chk=1
  612662 -> a+ACY-b -> 612662 len=3 chk=1
  26 -> +ACY- -> 26 len=1 chk=1
  f09f9880 -> +2D3eAA- -> f09f9880 len=1 chk=1
  78c3a979c3a9c3a97a -> x+AOk-y+AOkA6Q-z -> 78c3a979c3a9c3a97a len=6 chk=1
   ->  ->  len=0 chk=1
  2d -> - -> 2d len=1 chk=1
  2b2d -> +ACs-- -> 2b2d len=2 chk=1
  612b62 -> a+ACs-b -> 612b62 len=3 chk=1
  c3a92d -> +AOk-- -> c3a92d len=2 chk=1
  c3a961 -> +AOk-a -> c3a961 len=2 chk=1
  dec +AGEAYgBj-: u8=616263 len=3 chk=1 sub1=b up=ABC
  dec +AGE-: u8=61 len=1 chk=1 sub1= up=A
  dec +AGE: u8=61 len=1 chk=1 sub1= up=A
  dec +AG-: u8=3f len=1 chk=0 sub1= up=?
  dec +-: u8=2b len=1 chk=1 sub1= up=+ACs-
  dec +: u8= len=0 chk=1 sub1= up=
  dec &AGE-: u8=264147452d len=5 chk=1 sub1=A up=+ACY-AGE-
  dec &-: u8=262d len=2 chk=1 sub1=- up=+ACY--
  dec &: u8=26 len=1 chk=1 sub1= up=+ACY-
  dec &AGEAYgBj-: u8=26414745415967426a2d len=10 chk=1 sub1=A up=+ACY-AGEAYGBJ-
  dec +2D3eAA-: u8=f09f9880 len=1 chk=1 sub1= up=+2D3eAA-
  dec +2D3-: u8=3f len=1 chk=0 sub1= up=?
  dec é: u8=3f3f len=2 chk=0 sub1=? up=??
  dec a~b: u8=617e62 len=3 chk=0 sub1=+AH4- up=A+AH4-B
  dec A&B: u8=412642 len=3 chk=1 sub1=+ACY- up=A+ACY-B
  dec +ZeVnLIqe: u8=e697a5e69cace8aa9e len=3 chk=1 sub1=+Zyw- up=+ZeVnLIqe-
  dec +ZeVnLIqe-x: u8=e697a5e69cace8aa9e78 len=4 chk=1 sub1=+Zyw- up=+ZeVnLIqe-X
  dec &ZeVnLIqe-: u8=265a65566e4c4971652d len=10 chk=1 sub1=Z up=+ACY-ZEVNLIQE-
  dec &ZeVnLIqe: u8=265a65566e4c497165 len=9 chk=1 sub1=Z up=+ACY-ZEVNLIQE
  dec +!: u8=21 len=1 chk=0 sub1= up=+ACE-
== UTF7-IMAP ["mUTF-7"] PHP Warning:  mb_preferred_mime_name(): No MIME preferred name corresponding to "UTF7-IMAP" in %s on line %d

  4869204d6f6d202de298ba2d21 -> Hi Mom -&Jjo--! -> 4869204d6f6d202de298ba2d21 len=11 chk=1
  41e289a2ce912e -> A&ImIDkQ-. -> 41e289a2ce912e len=4 chk=1
  e697a5e69cace8aa9e -> &ZeVnLIqe- -> e697a5e69cace8aa9e len=3 chk=1
  7e5c262b -> ~\&-+ -> 7e5c262b len=4 chk=1
  612662 -> a&-b -> 612662 len=3 chk=1
  26 -> &- -> 26 len=1 chk=1
  f09f9880 -> &2D3eAA- -> f09f9880 len=1 chk=1
  78c3a979c3a9c3a97a -> x&AOk-y&AOkA6Q-z -> 78c3a979c3a9c3a97a len=6 chk=1
   ->  ->  len=0 chk=1
  2d -> - -> 2d len=1 chk=1
  2b2d -> +- -> 2b2d len=2 chk=1
  612b62 -> a+b -> 612b62 len=3 chk=1
  c3a92d -> &AOk-- -> c3a92d len=2 chk=1
  c3a961 -> &AOk-a -> c3a961 len=2 chk=1
  dec +AGEAYgBj-: u8=2b414745415967426a2d len=10 chk=1 sub1=A up=+AGEAYGBJ-
  dec +AGE-: u8=2b4147452d len=5 chk=1 sub1=A up=+AGE-
  dec +AGE: u8=2b414745 len=4 chk=1 sub1=A up=+AGE
  dec +AG-: u8=2b41472d len=4 chk=1 sub1=A up=+AG-
  dec +-: u8=2b2d len=2 chk=1 sub1=- up=+-
  dec +: u8=2b len=1 chk=1 sub1= up=+
  dec &AGE-: u8=3f len=1 chk=0 sub1= up=?
  dec &-: u8=26 len=1 chk=1 sub1= up=&-
  dec &: u8=3f len=1 chk=0 sub1= up=?
  dec &AGEAYgBj-: u8=3f3f3f len=3 chk=0 sub1=? up=???
  dec +2D3eAA-: u8=2b3244336541412d len=8 chk=1 sub1=2 up=+2D3EAA-
  dec +2D3-: u8=2b3244332d len=5 chk=1 sub1=2 up=+2D3-
  dec é: u8=3f3f len=2 chk=0 sub1=? up=??
  dec a~b: u8=617e62 len=3 chk=1 sub1=~ up=A~B
  dec A&B: u8=413f len=2 chk=0 sub1=? up=A?
  dec +ZeVnLIqe: u8=2b5a65566e4c497165 len=9 chk=1 sub1=Z up=+ZEVNLIQE
  dec +ZeVnLIqe-x: u8=2b5a65566e4c4971652d78 len=11 chk=1 sub1=Z up=+ZEVNLIQE-X
  dec &ZeVnLIqe-: u8=e697a5e69cace8aa9e len=3 chk=1 sub1=&Zyw- up=&ZeVnLIqe-
  dec &ZeVnLIqe: u8=e697a5e69cace8aa9e3f len=4 chk=0 sub1=&Zyw- up=&ZeVnLIqe-?
  dec +!: u8=2b21 len=2 chk=1 sub1=! up=+!
