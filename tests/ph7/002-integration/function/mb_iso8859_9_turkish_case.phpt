--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ISO-8859-9 cases by Turkish rules in every mode (i and the dotless i each with their own capital) and in a case-blind search; Windows-1254 does not
--SKIPIF--
<?php if (!extension_loaded('mbstring')) die('skip mbstring required'); ?>
--FILE--
<?php
foreach (["ISO-8859-9", "Windows-1254"] as $e) {
  $s = mb_convert_encoding("iIıİ ix", $e, "UTF-8");
  echo $e, ":";
  foreach ([MB_CASE_UPPER, MB_CASE_LOWER, MB_CASE_TITLE, MB_CASE_FOLD, MB_CASE_UPPER_SIMPLE, MB_CASE_LOWER_SIMPLE, MB_CASE_TITLE_SIMPLE, MB_CASE_FOLD_SIMPLE] as $m) echo " ", bin2hex(mb_convert_case($s, $m, $e));
  echo " | ", bin2hex(mb_strtoupper($s, $e)), " ", bin2hex(mb_strtolower($s, $e)), " ", bin2hex(mb_ucfirst(mb_convert_encoding("ix", $e, "UTF-8"), $e)), " ", bin2hex(mb_lcfirst(mb_convert_encoding("Ix", $e, "UTF-8"), $e)), " ", var_export(mb_stripos($s, mb_convert_encoding("I", $e, "UTF-8"), 0, $e), true), "\n";
}
--EXPECT--
ISO-8859-9: dd4949dd20dd58 69fdfd69206978 ddfdfd6920dd78 69fdfd69206978 dd4949dd20dd58 69fdfd69206978 ddfdfd6920dd78 69fdfd69206978 | dd4949dd20dd58 69fdfd69206978 dd78 fd78 1
Windows-1254: 494949dd204958 6969fd693f206978 4969fd693f204978 6969fd693f206978 494949dd204958 6969fd69206978 4969fd69204978 6969fddd206978 | 494949dd204958 6969fd693f206978 4978 6978 0
