--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The html entity family speaks php's other twelve charsets
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
echo "-> single-byte code pages map their bytes\n";
echo htmlentities("\x80 \x8a \x99 \xe9", ENT_QUOTES, 'cp1252'), "\n";
echo htmlentities("\xa4 \xbd \xa9", ENT_QUOTES, 'ISO-8859-15'), "\n";
echo htmlentities("\x88 \xb9 \xa9", ENT_QUOTES, 'Windows-1251'), "\n";
echo htmlentities("\x9a \x9c \xbf", ENT_QUOTES, 'KOI8-R'), "\n";
echo htmlentities("\xa5 \xaa \xdb", ENT_QUOTES, 'MacRoman'), "\n";
echo bin2hex(html_entity_decode('&euro;&trade;&hearts;&#x410;', ENT_QUOTES, 'cp1252')), "\n";
echo bin2hex(html_entity_decode('&#x410;&#x44f;&copy;&euro;', ENT_QUOTES, 'koi8-r')), "\n";
echo bin2hex(html_entity_decode('&#x410;&#x2116;&sect;', ENT_QUOTES, 'iso-8859-5')), "\n";
echo bin2hex(html_entity_decode('&Acy;&numero;&boxV;', ENT_QUOTES | ENT_HTML5, 'cp866')), "\n";
echo "-> an undefined byte passes through\n";
echo bin2hex(htmlentities("\x81\x8d", ENT_QUOTES, 'cp1252')), ' ', bin2hex(htmlentities("\x98", ENT_QUOTES, 'cp1251')), "\n";
echo "-> multibyte sets are validated, and named nothing\n";
echo bin2hex(htmlspecialchars("\x82\xa0<\x81", ENT_QUOTES, 'Shift_JIS')), "|", htmlspecialchars("\x82\xa0<\x81", ENT_QUOTES | ENT_SUBSTITUTE, 'SJIS'), "\n";
echo htmlspecialchars("\xa4\x40 \x80 <", ENT_QUOTES, 'BIG5') === "\xa4\x40 \x80 &lt;" ? "big5 ok\n" : "big5 differs\n";
echo bin2hex(htmlspecialchars("\x8f\xa1\xa1\x8e\xb1<\xa0", ENT_QUOTES | ENT_IGNORE, 'EUC-JP')), "\n";
echo bin2hex(htmlspecialchars("\xa1\xa1\x8e", ENT_QUOTES | ENT_SUBSTITUTE, 'GB2312')), "\n";
echo htmlentities("\xa4\x40<", ENT_QUOTES, 'BIG5-HKSCS') === "\xa4\x40&lt;" ? "hkscs ok\n" : "hkscs differs\n";
echo html_entity_decode('&lt;&#65;&bsol;&#x7e;&eacute;', ENT_QUOTES | ENT_HTML5, 'EUC-JP'), ' ', html_entity_decode('&bsol;&#x7e;', ENT_QUOTES | ENT_HTML5, 'BIG5'), "\n";
echo "-> every byte, every doctype, every flag set\n";
$all = ''; for ($b = 0; $b < 256; $b++) $all .= chr($b);
foreach (['ISO-8859-1', 'cp1252', 'ISO-8859-15', 'cp1251', 'ISO-8859-5', 'cp866', 'KOI8-R', 'MacRoman', 'BIG5', 'GB2312', 'BIG5-HKSCS', 'Shift_JIS', 'EUC-JP'] as $cs) {
    $h = '';
    foreach ([ENT_HTML401, ENT_HTML5, ENT_XHTML, ENT_XML1] as $d) foreach ([0, ENT_DISALLOWED, ENT_SUBSTITUTE, ENT_IGNORE] as $x) {
        $f = ENT_QUOTES | $d | $x;
        $h .= @htmlentities($all, $f, $cs) . '|' . htmlspecialchars($all, $f, $cs) . '|';
        for ($b = 0x80; $b < 0x100; $b++) $h .= @htmlentities(chr($b), $f, $cs) . htmlspecialchars(chr($b) . 'a', $f, $cs);
        $h .= serialize(get_html_translation_table(HTML_ENTITIES, $f, $cs)) . serialize(get_html_translation_table(HTML_SPECIALCHARS, $f, $cs));
        $h .= html_entity_decode('&euro;&nbsp;&Acy;&le;&nvle;&fjlig;&Tab;&bsol;&#x2122;&#128;&#x7e;', $f, $cs);
    }
    echo $cs, ' ', md5($h), "\n";
}
echo "-> an omitted or empty charset is the default one\n";
ini_set('default_charset', 'cp1252');
echo htmlentities("\x80\xe9"), ' ', htmlentities("\x80", ENT_QUOTES, ''), ' ', bin2hex(html_entity_decode('&euro;')), "\n";
ini_set('default_charset', 'KOI8-R');
echo bin2hex(html_entity_decode('&#x410;', ENT_QUOTES, null)), ' ', htmlentities("\xbf"), "\n";
ini_set('default_charset', 'UTF-8');
echo htmlentities("\u{20ac}"), "\n";
--EXPECTF--
-> single-byte code pages map their bytes
&euro; &Scaron; &trade; &eacute;
&euro; &oelig; &copy;
&euro; ¹ &copy;
&nbsp; &deg; &copy;
&bull; &trade; &euro;
8099266865617274733b2623783431303b
e1d1bf266575726f3b
b0f0fd
80fcba
-> an undefined byte passes through
818d 98
-> multibyte sets are validated, and named nothing
|‚ &lt;&#xFFFD;
big5 ok
8fa1a18eb1266c743b
a1a1262378464646443b

Notice: htmlentities(): Only basic entities substitution is supported for multi-byte encodings other than UTF-8; functionality is equivalent to htmlspecialchars in %s on line 19
hkscs ok
<A&bsol;&#x7e;&eacute; \&#x7e;
-> every byte, every doctype, every flag set
ISO-8859-1 311ec2b0d1802fc8315574440a270e55
cp1252 9cdd1429909d06c32c09e0f110dbe21b
ISO-8859-15 d163aace3dcf11632372694980b36ded
cp1251 2c046e590e3ea3e72645b60d6fd8840d
ISO-8859-5 e8c6ea591a8e98cd184a50d62281086b
cp866 bed564586d4ac7f4821b1a1307fec679
KOI8-R c06e4a66e5d945d03df2a56027f0cea8
MacRoman f626d88d1710dfed102be29f24210a1d
BIG5 99d3e6b8dcd0f0c14e3577d48e43da24
GB2312 0dbcbaacf0c2f2e4c5f9e1250ec03f79
BIG5-HKSCS 3079c26038f6c25408afb12d1628d103
Shift_JIS 29ad882e51381dcb804861ec652efb75
EUC-JP 73395a57f211d737e56084b323de8332
-> an omitted or empty charset is the default one
&euro;&eacute; &euro; 80
e1 &copy;
&euro;
