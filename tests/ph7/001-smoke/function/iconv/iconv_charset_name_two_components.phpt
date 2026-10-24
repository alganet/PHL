--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv() reads a charset name as glibc's first two '/' components, so ISO-10646/UTF8 is UTF-8
--SKIPIF--
<?php
// The name grammar is glibc's; a php over another iconv (libiconv on macOS and
// Windows) answers its library's.
if (function_exists('zend_version') && (!defined('ICONV_IMPL') || ICONV_IMPL !== 'glibc')) {
    echo 'skip the oracle iconv is not glibc';
}
?>
--FILE--
<?php
/* glibc splits a charset argument on '/' into a triplet and the code-set name
 * is its first TWO components, each normalised like any name (case folded, junk
 * characters dropped). For nearly every name the second is empty -- `UTF-8/`
 * and `UTF-8//TRANSLIT` -- but ISO-10646's encodings are named with one:
 * `ISO-10646/UTF8` is UTF-8. A second component no name has names nothing, and
 * with a single '/' there is no third component, so a ',' there is part of the
 * name rather than a handler list. */
foreach (['ISO-10646/UTF8', 'iso-10646/utf-8', 'ISO-10646/ UTF8 ', 'ISO-10646/U TF8', "ISO-10646/\tUTF8",
          'ISO-10646/UTF8/', 'ISO-10646/UTF8/ ', 'ISO-10646/UTF8//TRANSLIT', 'ISO-10646/UTF8/X/TRANSLIT',
          'ISO-10646/UTF8/,TRANSLIT', 'ISO-10646/UTF8,TRANSLIT', 'ISO 10646/UTF8', 'ISO-10646/UTF8X',
          'ISO-10646/ASCII', 'UTF8/ISO-10646', 'LATIN1/UTF8', 'UTF-8/X', 'UTF-8/', '/UTF8', '//UTF8'] as $icnN) {
    $icnTo = @iconv('UTF-8', $icnN, "a\u{e9}");
    $icnFrom = @iconv($icnN, 'UTF-8', "a\u{e9}");
    printf("%-28s %s %s\n", json_encode($icnN), $icnTo === false ? 'false' : bin2hex($icnTo), $icnFrom === false ? 'false' : bin2hex($icnFrom));
}
/* The ISO-10646 spelling reaches the //TRANSLIT handler and the string family too. */
var_dump(bin2hex(iconv('UTF-8', 'ASCII//TRANSLIT', "\u{e9}")), iconv_strlen("a\u{e9}", 'ISO-10646/UTF8'),
         iconv_substr("a\u{e9}b", 1, 1, 'ISO-10646/UTF-8'));
?>
--EXPECT--
"ISO-10646\/UTF8"            61c3a9 61c3a9
"iso-10646\/utf-8"           61c3a9 61c3a9
"ISO-10646\/ UTF8 "          61c3a9 61c3a9
"ISO-10646\/U TF8"           61c3a9 61c3a9
"ISO-10646\/\tUTF8"          61c3a9 61c3a9
"ISO-10646\/UTF8\/"          61c3a9 61c3a9
"ISO-10646\/UTF8\/ "         61c3a9 61c3a9
"ISO-10646\/UTF8\/\/TRANSLIT" 61c3a9 61c3a9
"ISO-10646\/UTF8\/X\/TRANSLIT" 61c3a9 61c3a9
"ISO-10646\/UTF8\/,TRANSLIT" 61c3a9 61c3a9
"ISO-10646\/UTF8,TRANSLIT"   false false
"ISO 10646\/UTF8"            false false
"ISO-10646\/UTF8X"           false false
"ISO-10646\/ASCII"           false false
"UTF8\/ISO-10646"            false false
"LATIN1\/UTF8"               false false
"UTF-8\/X"                   false false
"UTF-8\/"                    61c3a9 61c3a9
"\/UTF8"                     false false
"\/\/UTF8"                   61c3a9 61c3a9
string(2) "65"
int(2)
string(2) "é"
