--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_str_split() walks php's lead-byte length table for UTF-8, SJIS, EUC-JP, EUC-KR and UHC, so a lead byte takes what follows it unchecked
--FILE--
<?php
/* php splits UTF-8, SJIS, EUC-JP, EUC-KR and UHC by the byte length each lead
 * byte CLAIMS -- its mblen table -- without decoding: a lead byte swallows what
 * follows it whether or not that is a character, and a claim past the end is
 * cut at the end. Every other encoding is split by its decoder. */
foreach ([['UTF-8', "\x80\xC3A"], ['UTF-8', "\xE3\xC3\xFF\x80&\r"], ['UTF-8', "a\xF0bc"], ['UTF-8', "\xF5\xC0\xC1"],
          ['EUC-JP', "\x8FAB\x8EC"], ['EUC-KR', "\xFE\xFE\xC3\x80\x80\xFF\x00\x80\x93"], ['UHC', "\xFE&\xFEA"],
          ['SJIS', "\x81 \xA0\xE0"], ['UTF-8', "\xE3\x81"]] as [$mbsEnc, $mbsStr]) {
    echo str_pad($mbsEnc, 7), bin2hex($mbsStr), ' ', implode(',', array_map('bin2hex', mb_str_split($mbsStr, 1, $mbsEnc))),
         ' | ', implode(',', array_map('bin2hex', mb_str_split($mbsStr, 2, $mbsEnc))), "\n";
}
/* the decoder path, for contrast: UTF-16 and ASCII */
echo implode(',', array_map('bin2hex', mb_str_split("\x00a\xD8\x00\x00b", 1, 'UTF-16BE'))), ' ',
     implode(',', array_map('bin2hex', mb_str_split("a\xFFb", 2, 'ASCII'))), "\n";
?>
--EXPECT--
UTF-8  80c341 80,c341 | 80c341
UTF-8  e3c3ff80260d e3c3ff,80,26,0d | e3c3ff80,260d
UTF-8  61f06263 61,f06263 | 61f06263
UTF-8  f5c0c1 f5,c0,c1 | f5c0,c1
EUC-JP 8f41428e43 8f4142,8e43 | 8f41428e43
EUC-KR fefec38080ff008093 fefe,c380,80,ff,00,80,93 | fefec380,80ff,0080,93
UHC    fe26fe41 fe26,fe41 | fe26fe41
SJIS   8120a0e0 8120,a0,e0 | 8120a0,e0
UTF-8  e381 e381 | e381
0061,003f,0062 61ff,62
