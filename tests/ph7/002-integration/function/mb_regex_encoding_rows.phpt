--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_ereg matches text of every regex encoding php names, in Oniguruma's terms
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$h = fn($v) => is_string($v) ? bin2hex($v) : json_encode($v);
$cv = fn($s, $e) => mb_convert_encoding($s, $e, 'UTF-8');
$show = function ($m) use ($h) { $o = []; foreach ($m as $k => $v) $o[] = bin2hex((string)$k) . '=' . $h($v); return implode(',', $o); };

// the rows: their names, the answer (the row's first name), and the refused
foreach (['UTF-16', 'UTF-16BE', 'utf-16le', 'UTF-32', 'ucs-4le', 'BIG-FIVE', 'gb2312', 'EUC_TW', 'euckr', 'KOI8-R',
    'ISO8859-5', 'ISO-8859-16', 'GB-2312', 'KOI-8R', 'ISO-8859-11', 'ISO-8859-12', 'KOI8'] as $n) {
    try { mb_regex_encoding($n); echo "$n => ", mb_regex_encoding(), "\n"; }
    catch (ValueError $e) { echo "$n => ", $e->getMessage(), "\n"; }
}

// one text per encoding: groups, offsets, case, replace, split, search
foreach (['EUC-JP', 'SJIS', 'BIG5', 'EUC-KR', 'EUC-CN', 'EUC-TW', 'ISO-8859-5', 'KOI8-R', 'UTF-16LE', 'UCS-4'] as $e) {
    mb_regex_encoding($e);
    $s = $cv($e === 'ISO-8859-5' || $e === 'KOI8-R' ? 'ab Жук xY' : ($e === 'EUC-KR' ? 'ab 한국 xY' : ($e === 'BIG5' || $e === 'EUC-TW' ? 'ab 中文 xY' : ($e === 'EUC-CN' ? 'ab 中文 xY' : 'ab 日本 xY'))), $e);
    $m = [];
    var_dump(mb_ereg($cv('(\w+) (\w+)', $e), $s, $m));
    echo "$e regs ", $show($m), "\n";
    echo "$e eregi ", $h(mb_eregi($cv('XY', $e), $s)), "\n";
    echo "$e replace ", $h(mb_ereg_replace($cv('\w+', $e), $cv('<\0>', $e), $s)), "\n";
    echo "$e split ", json_encode(array_map('bin2hex', mb_split($cv(' ', $e), $s))), "\n";
    mb_ereg_search_init($s, $cv('\S+', $e));
    $p = []; while (($r = mb_ereg_search_pos()) !== false) $p[] = implode(':', $r);
    echo "$e search ", implode(' ', $p), "\n";
}

// a CJK encoding's classes are ASCII ones, but every multibyte character is a word character;
// its ranges run in the encoding's own code order, and a hex escape names a code value
mb_regex_encoding('EUC-JP');
$s = $cv('かなカナ漢字', 'EUC-JP');
foreach (['[[:alpha:]]', '\w+', '\W', '[[:graph:]]+', '\b', '[あ-ん]+', '\x{a4ab}', '\xa4\xab', '[\x{a4a1}-\x{a4f3}]+', '\x{a4}', '\xa4'] as $p) {
    $m = [];
    $r = mb_ereg($cv($p, 'EUC-JP'), $s, $m);
    echo "EUC-JP $p ", $h($r), ' ', $h($m[0] ?? null), "\n";
}

// php steps a zero-width match one BYTE, inside a character too, and a zero-width
// match ahead of the cursor is replaced twice
foreach (['UTF-8' => 'あb', 'SJIS' => "\x83\x41b", 'EUC-JP' => "\xa4\xa2b"] as $e => $s) {
    mb_regex_encoding($e);
    echo "$e ", bin2hex(mb_ereg_replace('x*', '-', $s)), ' ', bin2hex(mb_ereg_replace('$', '-', $s)), ' ',
        bin2hex(mb_ereg_replace('\b', '|', $s)), ' ', json_encode(array_map('bin2hex', mb_split('(?=b)', $s))), "\n";
}

// a group name is reported in the regex encoding's own bytes
mb_regex_encoding('UTF-16LE');
$m = [];
mb_ereg($cv('(?<n>.)', 'UTF-16LE'), $cv('z', 'UTF-16LE'), $m);
echo $show($m), "\n";
mb_regex_encoding('UTF-8');
?>
--EXPECTF--
UTF-16 => UTF-16
UTF-16BE => UTF-16
utf-16le => UTF-16LE
UTF-32 => UCS-4
ucs-4le => UCS-4LE
BIG-FIVE => BIG5
gb2312 => EUC-CN
EUC_TW => EUC-TW
euckr => EUC-KR
KOI8-R => KOI8R
ISO8859-5 => ISO-8859-5
ISO-8859-16 => ISO-8859-16
GB-2312 => mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "GB-2312" given
KOI-8R => mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "KOI-8R" given
ISO-8859-11 => mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "ISO-8859-11" given
ISO-8859-12 => mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "ISO-8859-12" given
KOI8 => mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "KOI8" given
bool(true)
EUC-JP regs 30=616220c6fccbdc,31=6162,32=c6fccbdc
EUC-JP eregi true
EUC-JP replace 3c61623e203cc6fccbdc3e203c78593e
EUC-JP split ["6162","c6fccbdc","7859"]
EUC-JP search 0:2 3:4 8:2
bool(true)
SJIS regs 30=61622093fa967b,31=6162,32=93fa967b
SJIS eregi true
SJIS replace 3c61623e203c93fa967b3e203c78593e
SJIS split ["6162","93fa967b","7859"]
SJIS search 0:2 3:4 8:2
bool(true)
BIG5 regs 30=616220a4a4a4e5,31=6162,32=a4a4a4e5
BIG5 eregi true
BIG5 replace 3c61623e203ca4a4a4e53e203c78593e
BIG5 split ["6162","a4a4a4e5","7859"]
BIG5 search 0:2 3:4 8:2
bool(true)
EUC-KR regs 30=616220c7d1b1b9,31=6162,32=c7d1b1b9
EUC-KR eregi true
EUC-KR replace 3c61623e203cc7d1b1b93e203c78593e
EUC-KR split ["6162","c7d1b1b9","7859"]
EUC-KR search 0:2 3:4 8:2
bool(true)
EUC-CN regs 30=616220d6d0cec4,31=6162,32=d6d0cec4
EUC-CN eregi true
EUC-CN replace 3c61623e203cd6d0cec43e203c78593e
EUC-CN split ["6162","d6d0cec4","7859"]
EUC-CN search 0:2 3:4 8:2
bool(true)
EUC-TW regs 30=616220c4e3c5c6,31=6162,32=c4e3c5c6
EUC-TW eregi true
EUC-TW replace 3c61623e203cc4e3c5c63e203c78593e
EUC-TW split ["6162","c4e3c5c6","7859"]
EUC-TW search 0:2 3:4 8:2
bool(true)
ISO-8859-5 regs 30=616220b6e3da,31=6162,32=b6e3da
ISO-8859-5 eregi true
ISO-8859-5 replace 3c61623e203cb6e3da3e203c78593e
ISO-8859-5 split ["6162","b6e3da","7859"]
ISO-8859-5 search 0:2 3:3 7:2
bool(true)
KOI8-R regs 30=616220f6d5cb,31=6162,32=f6d5cb
KOI8-R eregi true
KOI8-R replace 3c61623e203cf6d5cb3e203c78593e
KOI8-R split ["6162","f6d5cb","7859"]
KOI8-R search 0:2 3:3 7:2
bool(true)
UTF-16LE regs 30=610062002000e5652c67,31=61006200,32=e5652c67
UTF-16LE eregi true
UTF-16LE replace 3c005c0030003e0020003c005c0030003e0020003c005c0030003e00
UTF-16LE split ["61006200","e5652c67","78005900"]
UTF-16LE search 0:4 6:4 12:4
bool(true)
UCS-4 regs 30=000000610000006200000020000065e50000672c,31=0000006100000062,32=000065e50000672c
UCS-4 eregi true
UCS-4 replace 0000003c0000005c000000300000003e000000200000003c0000005c000000300000003e000000200000003c0000005c000000300000003e
UCS-4 split ["0000006100000062","000065e50000672c","0000007800000059"]
UCS-4 search 0:8 12:8 24:8
EUC-JP [[:alpha:]] false null
EUC-JP \w+ true a4aba4caa5aba5cab4c1bbfa
EUC-JP \W false null
EUC-JP [[:graph:]]+ true a4aba4caa5aba5cab4c1bbfa
EUC-JP \b true false
EUC-JP [あ-ん]+ true a4aba4ca
EUC-JP \x{a4ab} true a4ab
EUC-JP \xa4\xab true a4ab
EUC-JP [\x{a4a1}-\x{a4f3}]+ true a4aba4ca

Warning: mb_ereg(): mbregex compile err: invalid code point value in %s on line 34
EUC-JP \x{a4} false null

Warning: mb_ereg(): mbregex compile err: too short multibyte code string in %s on line 34
EUC-JP \xa4 false null
UTF-8 2de32d812d822d622d e38182622d2d 7ce37c817c82627c7c ["e38182","62"]
SJIS 2d832d412d622d 8341622d2d 7c8341627c7c ["8341","62"]
EUC-JP 2da42da22d622d a4a2622d2d 7ca4a2627c7c ["a4a2","62"]
30=7a00,31=7a00,6e00=7a00
