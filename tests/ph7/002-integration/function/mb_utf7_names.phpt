--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
UTF-7 and UTF7-IMAP as names: the list, the aliases, no MIME name for UTF7-IMAP, either as the internal encoding, mb_convert_variables() into one, and the refusals
--SKIPIF--
<?php if (!extension_loaded('mbstring')) die('skip mbstring required'); ?>
--FILE--
<?php
echo json_encode(array_values(array_intersect(mb_list_encodings(), ['UTF-16LE','UTF-8','UTF-7','UTF7-IMAP','ASCII']))), "\n";
foreach (['UTF-7','UTF7-IMAP','utf7','mUTF-7'] as $e) { echo $e, " ", json_encode(mb_encoding_aliases($e)), " ", var_export(@mb_preferred_mime_name($e), true), "\n"; }
var_dump(mb_preferred_mime_name('UTF7-IMAP'));
var_dump(mb_internal_encoding('UTF7-IMAP'), mb_internal_encoding(), mb_strlen("&ZeVnLIqe-"), mb_strtoupper("a&ZeVnLIqe-b"), mb_internal_encoding('UTF-8'));
$v = ["Inbox/\u{65E5}\u{672C}", "x" => "&"]; mb_convert_variables('UTF7-IMAP', 'UTF-8', $v); var_dump($v);
foreach (['mb_ord', 'mb_chr'] as $f) { try { $f($f === 'mb_ord' ? 'a' : 65, 'UTF-7'); } catch (ValueError $e) { echo $e->getMessage(), "\n"; } }
try { mb_str_pad("x", 3, "+", STR_PAD_RIGHT, 'UTF-7'); } catch (ValueError $e) { echo $e->getMessage(), "\n"; }
echo mb_str_pad("x", 1, "+", STR_PAD_RIGHT, 'UTF-7'), "\n";
--EXPECTF--
["UTF-16LE","UTF-8","UTF-7","UTF7-IMAP","ASCII"]
UTF-7 ["utf7"] 'UTF-7'
UTF7-IMAP ["mUTF-7"] false
utf7 ["utf7"] 'UTF-7'
mUTF-7 ["mUTF-7"] false
PHP Warning:  mb_preferred_mime_name(): No MIME preferred name corresponding to "UTF7-IMAP" in %s on line %d
bool(false)
bool(true)
string(9) "UTF7-IMAP"
int(3)
string(12) "A&ZeVnLIqe-B"
bool(true)
array(2) {
  [0]=>
  string(14) "Inbox/&ZeVnLA-"
  ["x"]=>
  string(2) "&-"
}
mb_ord() does not support the "UTF-7" encoding
mb_chr() does not support the "UTF-7" encoding
mb_str_pad(): Argument #3 ($pad_string) must not be empty
x
