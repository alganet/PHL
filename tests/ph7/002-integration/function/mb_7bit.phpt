--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring's 7bit is ASCII under its own name: converts, measures and detects as php's does
--FILE--
<?php
/* php's 7bit answers every question ASCII does -- a byte past 0x7F is an error
 * read, '?' written -- but it reports 7bit as its MIME name, and detection
 * takes it out of a candidate list as it does 8bit. */
function t($f) { try { $r = $f(); return is_string($r) ? bin2hex($r) : (is_array($r) ? json_encode(array_map('bin2hex', $r)) : var_export($r, true)); } catch (Throwable $e) { return get_class($e) . ': ' . $e->getMessage(); } }
mt_srand(12); $pool = ["a", "Z", " ", "\x80", "\xff", "\xe6\x97\xa5", "\x00", "~", "\x7f"]; $o = '';
for ($n = 0; $n < 2000; $n++) { $s = ''; $k = mt_rand(0, 6); for ($j = 0; $j < $k; $j++) $s .= $pool[mt_rand(0, 8)]; $e = '7bit';
  $o .= implode('|', [t(fn() => mb_convert_encoding($s, 'UTF-8', $e)), t(fn() => mb_convert_encoding($s, $e, 'UTF-8')), t(fn() => mb_strlen($s, $e)), t(fn() => mb_check_encoding($s, $e)), t(fn() => mb_substr($s, 1, 2, $e)), t(fn() => mb_strcut($s, 1, 2, $e)), t(fn() => mb_strtoupper($s, $e)), t(fn() => mb_str_split($s, 2, $e)), t(fn() => mb_scrub($s, $e)), t(fn() => mb_strpos($s, "a", 0, $e)), t(fn() => mb_strwidth($s, $e)), t(fn() => mb_ord($s === '' ? 'a' : $s, $e)), t(fn() => mb_chr(0x41, $e)), t(fn() => mb_chr(0xe9, $e))]) . "\n"; }
echo "fuzz: ", md5($o), "\n";
echo json_encode(mb_encoding_aliases("7bit")), " ", mb_preferred_mime_name("7bit"), " ", mb_preferred_mime_name("ASCII"), "\n";
echo bin2hex(mb_convert_encoding("a\xff", "UTF-8", "7bit")), " ", bin2hex(mb_convert_encoding("a\xff", "UTF-8", "7bit,UTF-8")), "\n";
foreach ([['7bit'], ['7bit', '8bit'], ['7bit', 'ASCII'], ['7bit', 'UTF-8']] as $l) foreach (["abc", "ab\x80"] as $s) echo json_encode($l), " ", bin2hex($s), ": ", t(fn() => mb_detect_encoding($s, $l)), " ", t(fn() => mb_detect_encoding($s, $l, true)), "\n";
var_dump(mb_internal_encoding('7bit'), mb_internal_encoding(), mb_strlen("a\x80")); mb_internal_encoding('UTF-8');
echo mb_encode_mimeheader("héllo", "7bit", "B"), " ", mb_encode_mimeheader("hello wörld", "7bit", "Q"), "\n";
$l = mb_list_encodings(); echo implode(", ", array_slice($l, array_search('7bit', $l), 2)), "\n";
--EXPECT--
fuzz: 21ca817852a2ba54b61ce297bd9fb96e
[] 7bit US-ASCII
613f 613f
["7bit"] 616263: false false
["7bit"] 616280: false false
["7bit","8bit"] 616263: false false
["7bit","8bit"] 616280: false false
["7bit","ASCII"] 616263: 4153434949 4153434949
["7bit","ASCII"] 616280: 4153434949 false
["7bit","UTF-8"] 616263: 5554462d38 5554462d38
["7bit","UTF-8"] 616280: 5554462d38 false
bool(true)
string(4) "7bit"
int(2)
=?7bit?B?aD9sbG8=?= hello =?7bit?Q?w=3Frld?=
7bit, 8bit
