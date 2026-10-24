--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_substr() writes a slice of SJIS, EUC-JP, EUC-KR or UHC back through the encoder, so an error character inside it is the substitute character
--FILE--
<?php
/* php slices a fixed-width encoding -- the one-byte ones, UCS-2, UCS-4 -- as
 * bytes, and decodes and re-encodes every other one, so under SJIS, EUC-JP,
 * EUC-KR and UHC an error character inside the slice comes back as the
 * substitute character, as it does under UTF-8. The one-byte case stays raw. */
foreach ([['SJIS', "\xE3\x26"], ['SJIS', "a\x81b\x82\xA0"], ['EUC-KR', "+\x80\xC3\xFF+\xFF"], ['UHC', "\xE3+\xA4\xFF&\xC3"],
          ['EUC-JP', "a\x8E\xFFb\xA4\xA2"], ['EUC-KR', "\xB0\xA1\xFF"], ['ASCII', "a\xFFb"], ['ISO-8859-6', "a\xA1b"]] as [$mbsEnc, $mbsStr]) {
    echo str_pad($mbsEnc, 11), bin2hex($mbsStr);
    foreach ([[0, null], [1, 1], [1, 2], [-2, null], [0, -1]] as [$mbsFrom, $mbsLen]) {
        echo ' ', bin2hex(mb_substr($mbsStr, $mbsFrom, $mbsLen, $mbsEnc));
    }
    echo "\n";
}
/* the substitute character is the one mb_substitute_character() names */
mb_substitute_character(0x2A);
echo bin2hex(mb_substr("a\xFF\x81", 0, 3, 'SJIS')), ' ';
mb_substitute_character('none');
echo bin2hex(mb_substr("a\xFF\x81", 0, 3, 'SJIS')), "\n";
mb_substitute_character(0x3F);
?>
--EXPECT--
SJIS       e326 3f   3f 
SJIS       61816282a0 61816282a0 8162 816282a0 816282a0 618162
EUC-KR     2b80c3ff2bff 2b3f3f2b3f 3f 3f3f 2b3f 2b3f3f2b
UHC        e32ba4ff26c3 3f3f263f 3f 3f26 263f 3f3f26
EUC-JP     618eff62a4a2 613f62a4a2 3f 3f62 62a4a2 613f62
EUC-KR     b0a1ff b0a13f 3f 3f b0a13f b0a1
ASCII      61ff62 61ff62 ff ff62 ff62 61ff
ISO-8859-6 61a162 61a162 a1 a162 a162 61a1
612a2a 61
