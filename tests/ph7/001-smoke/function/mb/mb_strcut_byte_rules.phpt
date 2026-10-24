--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_strcut() cuts UTF-8 by continuation bytes and SJIS, EUC-JP, EUC-KR and UHC by the lead-byte length table, as php does, valid input or not
--FILE--
<?php
/* mb_strcut() cuts BYTES. Under UTF-8 php moves the start back over the
 * continuation bytes (0x80..0xBF) it lands on and does the same at the end --
 * whether or not they belong to a valid sequence. Under SJIS, EUC-JP, EUC-KR and
 * UHC it walks the lead-byte length table, stepping by each lead byte's claimed
 * length and backing off the step that overshot. */
foreach ([['UTF-8', "\xE3\xC3\xFF\x80&\r"], ['UTF-8', "a\xE3\x81\x82b"], ['UTF-8', "\x80\x80a"], ['UTF-8', "ab\xC3"],
          ['EUC-KR', "\xC3\xE3\x80\x00\xFE\xA4-&"], ['UHC', "++\xFE\x00"], ['SJIS', "a\x81\x20b\xE0"], ['EUC-JP', "\x8FAB\x8EC"]] as [$mbcEnc, $mbcStr]) {
    echo str_pad($mbcEnc, 7), bin2hex($mbcStr);
    foreach ([[0, 2], [1, 2], [2, 3], [3, 1], [1, null], [-2, null], [0, 0]] as [$mbcFrom, $mbcLen]) {
        echo ' ', bin2hex(mb_strcut($mbcStr, $mbcFrom, $mbcLen, $mbcEnc));
    }
    echo "\n";
}
?>
--EXPECT--
UTF-8  e3c3ff80260d e3c3 c3 ff8026  c3ff80260d 260d 
UTF-8  61e3818262 61  e38182  e3818262 e3818262 
UTF-8  808061 8080 8080 61  808061 808061 
UTF-8  6162c3 6162 62c3 c3  62c3 62c3 
EUC-KR c3e38000fea42d26 c3e3 c3e3 8000 00 c3e38000fea42d26 2d26 
UHC    2b2bfe00 2b2b 2b fe00  2bfe00 fe00 
SJIS   61812062e0 61 8120 812062 62 812062e0 62e0 
EUC-JP 8f41428e43   8f4142  8f41428e43 8e43 
