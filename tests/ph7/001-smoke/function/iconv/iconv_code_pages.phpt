--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv() converts the single-byte code pages -- Windows-1252, -1251, -1254, ISO-8859-2 to -16, KOI8-R/U, CP866, CP850, ArmSCII-8 -- under glibc's names, and //TRANSLIT takes the first replacement the page holds
--SKIPIF--
<?php
// The tables, the names and the transliteration order are glibc's; a php over
// another iconv (libiconv on macOS and Windows) answers its library's.
if (function_exists('zend_version') && (!defined('ICONV_IMPL') || ICONV_IMPL !== 'glibc')) {
    echo 'skip the oracle iconv is not glibc';
}
?>
--FILE--
<?php
/* Every byte above 0x7F of each page, read through iconv: the bytes the page
 * leaves undefined are refused (glibc's answer; mbstring's is its `?`), and the
 * rest are summarised by a checksum of the UTF-8 they decode to. */
$icpPages = ['WINDOWS-1252', 'WINDOWS-1254', 'ISO-8859-2', 'ISO-8859-3', 'ISO-8859-4',
          'ISO-8859-5', 'ISO-8859-6', 'ISO-8859-7', 'ISO-8859-8', 'ISO-8859-9',
          'ISO-8859-10', 'ISO-8859-13', 'ISO-8859-14', 'ISO-8859-15', 'ISO-8859-16',
          'WINDOWS-1251', 'CP866', 'KOI8-R', 'KOI8-U', 'ARMSCII-8', 'CP850'];
foreach ($icpPages as $icpP) {
    $icpText = ''; $icpUndef = [];
    for ($icpB = 0x80; $icpB <= 0xFF; $icpB++) {
        $icpU = @iconv($icpP, 'UTF-8', chr($icpB));
        if ($icpU === false) { $icpUndef[] = sprintf('%02X', $icpB); continue; }
        $icpText .= $icpU;
        /* and every defined byte comes back from its character -- but for
         * ArmSCII-8's five doubled punctuation marks, see below */
        $icpBack = iconv('UTF-8', $icpP, $icpU);
        if ($icpBack !== chr($icpB)) printf("%s: %02X comes back as %s\n", $icpP, $icpB, bin2hex($icpBack));
    }
    printf("%-12s %08x undefined: %s\n", $icpP, crc32($icpText), $icpUndef ? implode(' ', $icpUndef) : '-');
}
/* A sample row of each, readable. */
foreach (['WINDOWS-1252' => "\x80\x93\x94", 'ISO-8859-2' => "\xB1\xE6\xEA", 'ISO-8859-5' => "\xB0\xD0\xEF",
          'ISO-8859-7' => "\xC1\xE1\xF9", 'KOI8-R' => "\xC1\xE2\xFF", 'CP850' => "\x80\x9B\xDB"] as $icpP => $icpS) {
    echo str_pad($icpP, 13), iconv($icpP, 'UTF-8', $icpS), "\n";
}
/* The undefined byte under //IGNORE is skipped like any other illegal one;
 * Windows-1252's five gaps are gaps here too (mbstring reads them as C1). */
var_dump(@iconv('ISO-8859-3', 'UTF-8', "a\xA5b"), iconv('ISO-8859-3', 'UTF-8//IGNORE', "a\xA5b"),
         @iconv('WINDOWS-1252', 'UTF-8', "\x81"), @iconv('UTF-8', 'WINDOWS-1252', "\u{81}"));
/* ArmSCII-8 holds five punctuation marks twice; glibc writes the ASCII byte. */
echo bin2hex(iconv('UTF-8', 'ARMSCII-8', '(),-.')), ' ', iconv('ARMSCII-8', 'UTF-8', "\xA5\xA4\xAB\xAC\xA9"), "\n";
/* glibc's names for them: a sample of each page's aliases, each reading 0xE0. */
foreach (['LATIN2', 'l2', 'CP912', 'ISO_8859-5:1988', 'CYRILLIC', 'ARABIC', 'ASMO-708', 'GREEK8',
          'ELOT_928', 'HEBREW', 'LATIN5', 'TS-5881', 'LATIN6', 'BALTIC', 'ISO-CELTIC', 'LATIN-9',
          'LATIN10', 'MS-CYRL', 'MS-TURK', 'MS-ANSI', 'CP1252', '866', 'CSIBM866', 'KOI8R', 'KOI8U',
          'ARMSCII8', '850', 'CSPC850MULTILINGUAL'] as $icpN) {
    echo str_pad($icpN, 20), iconv($icpN, 'UTF-8', "\xE0"), "\n";
}
/* //TRANSLIT: glibc's list of replacements is ORDERED and the first one the
 * target holds whole wins, so the answer depends on the page. */
foreach (["\u{1E2}", "\u{1D6B5}", "\u{20BD}", "\u{2033}", "\u{202F}", "\u{1D400}"] as $icpC) {
    echo bin2hex($icpC), ':';
    foreach (['ASCII', 'ISO-8859-1', 'ISO-8859-4', 'ISO-8859-7', 'WINDOWS-1251', 'CP850', 'ISO-2022-JP'] as $icpP) {
        echo ' ', bin2hex(iconv('UTF-8', "$icpP//TRANSLIT", $icpC));
    }
    echo "\n";
}
/* The string functions read a page too, and a slice goes through code points
 * and back, so ArmSCII-8's doubled marks come out as their ASCII bytes. */
var_dump(iconv_strlen("\xC1\xE2\xFF", 'KOI8-R'), bin2hex(iconv_substr("\xB1\xE6\xEA", 1, 1, 'ISO-8859-2')),
         iconv_strpos("\xC1\xE2\xFF", "\xFF", 0, 'KOI8-R'),
         bin2hex(iconv_substr("\xA5a\xA4", 0, 3, 'ARMSCII-8')));
var_dump(iconv_mime_decode('=?KOI8-R?B?wcL/?=', 0, 'UTF-8'),
         iconv_mime_encode('Subject', "\u{105}\u{107}", ['scheme' => 'Q', 'output-charset' => 'ISO-8859-2']));
?>
--EXPECT--
WINDOWS-1252 49285c31 undefined: 81 8D 8F 90 9D
WINDOWS-1254 d0f33b55 undefined: 81 8D 8E 8F 90 9D 9E
ISO-8859-2   abd061c3 undefined: -
ISO-8859-3   6adfa973 undefined: A5 AE BE C3 D0 E3 F0
ISO-8859-4   9168b32e undefined: -
ISO-8859-5   3bb66f3c undefined: -
ISO-8859-6   d7d2f329 undefined: A1 A2 A3 A5 A6 A7 A8 A9 AA AB AE AF B0 B1 B2 B3 B4 B5 B6 B7 B8 B9 BA BC BD BE C0 DB DC DD DE DF F3 F4 F5 F6 F7 F8 F9 FA FB FC FD FE FF
ISO-8859-7   0b755d30 undefined: AE D2 FF
ISO-8859-8   c17d796b undefined: A1 BF C0 C1 C2 C3 C4 C5 C6 C7 C8 C9 CA CB CC CD CE CF D0 D1 D2 D3 D4 D5 D6 D7 D8 D9 DA DB DC DD DE FB FC FF
ISO-8859-9   867a3b30 undefined: -
ISO-8859-10  b6a8dcc6 undefined: -
ISO-8859-13  e7ac080b undefined: -
ISO-8859-14  bbb6dad6 undefined: -
ISO-8859-15  dfa9b34a undefined: -
ISO-8859-16  99a22033 undefined: -
WINDOWS-1251 3c928dfa undefined: 98
CP866        0ce06f2d undefined: -
KOI8-R       36a68055 undefined: -
KOI8-U       fa824d7c undefined: -
ARMSCII-8: A4 comes back as 29
ARMSCII-8: A5 comes back as 28
ARMSCII-8: A9 comes back as 2e
ARMSCII-8: AB comes back as 2c
ARMSCII-8: AC comes back as 2d
ARMSCII-8    4c92afaf undefined: A1 FF
CP850        c5369ed1 undefined: -
WINDOWS-1252 €“”
ISO-8859-2   ąćę
ISO-8859-5   Аая
ISO-8859-7   Ααω
KOI8-R       аБЪ
CP850        Çø█
bool(false)
string(2) "ab"
bool(false)
bool(false)
28292c2d2e (),-.
LATIN2              ŕ
l2                  ŕ
CP912               ŕ
ISO_8859-5:1988     р
CYRILLIC            р
ARABIC              ـ
ASMO-708            ـ
GREEK8              ΰ
ELOT_928            ΰ
HEBREW              א
LATIN5              à
TS-5881             à
LATIN6              ā
BALTIC              ą
ISO-CELTIC          à
LATIN-9             à
LATIN10             à
MS-CYRL             а
MS-TURK             à
MS-ANSI             à
CP1252              à
866                 р
CSIBM866            р
KOI8R               Ю
KOI8U               Ю
ARMSCII8            Ո
850                 Ó
CSPC850MULTILINGUAL Ó
c7a2: 4145 c6 c6 4145 4145 92 4145
f09d9ab5: 3f 3f 3f ce 3f 3f 1b2442262e1b2842
e282bd: 525542 525542 525542 525542 f0f3e1 525542 1b24422762276527521b2842
e280b3: 3f b4b4 b4b4 3f 3f efef 1b2442216d1b2842
e280af: 20 a0 a0 a0 a0 ff 20
f09d9080: 41 41 41 41 41 41 41
int(3)
string(2) "e6"
int(2)
string(6) "286129"
string(6) "абЪ"
string(32) "Subject: =?ISO-8859-2?Q?=B1=E6?="
