--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_str_split() groups an ill-formed UTF-8 run by php's lead-byte table: the split swallows the byte after the run and disagrees with mb_strlen()
--FILE--
<?php
$msiT = ["\xe0\xa0\x63", "\xe0\x63", "\xc3\x63", "\xf0\x9f\x98\x63", "\xff\x63",
      "\xed\xa0\x63", "\xe0\xa0", "a\xffb"];
foreach ($msiT as $msiS) {
  $msiParts = mb_str_split($msiS);
  printf("%-12s strlen=%d count=%d split=%s\n", bin2hex($msiS), mb_strlen($msiS),
    count($msiParts), json_encode(array_map('bin2hex', $msiParts)));
  // The pieces always reassemble into the input.
  var_dump(implode('', $msiParts) === $msiS);
}
?>
--EXPECT--
e0a063       strlen=2 count=1 split=["e0a063"]
bool(true)
e063         strlen=2 count=1 split=["e063"]
bool(true)
c363         strlen=2 count=1 split=["c363"]
bool(true)
f09f9863     strlen=2 count=1 split=["f09f9863"]
bool(true)
ff63         strlen=2 count=2 split=["ff","63"]
bool(true)
eda063       strlen=3 count=1 split=["eda063"]
bool(true)
e0a0         strlen=1 count=1 split=["e0a0"]
bool(true)
61ff62       strlen=3 count=3 split=["61","ff","62"]
bool(true)
--CLEAN--
<?php
