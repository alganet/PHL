--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ENT_HTML5 encodes and decodes with HTML5's own entity table
--FILE--
<?php
$s = "\"'&;#<\u{20d2}>=\u{20e5}fj\t\n:";
foreach ([ENT_NOQUOTES, ENT_COMPAT, ENT_QUOTES] as $q) {
  echo htmlentities($s, $q | ENT_HTML5, 'UTF-8'), "\n";
  echo htmlentities($s, $q | ENT_HTML5, 'UTF-8', false), "\n";
  echo htmlspecialchars($s, $q | ENT_HTML5, 'UTF-8'), "\n";
}
echo htmlentities("&amp; &nesim; &DoubleDot; &fjlig; &bogus; &#9;", ENT_QUOTES | ENT_HTML5, 'UTF-8', false), "\n";
echo htmlentities("&DoubleDot; &fjlig;", ENT_QUOTES | ENT_HTML401, 'UTF-8', false), "\n";
echo htmlentities("\u{a8}fj<\u{20d2}", ENT_QUOTES | ENT_XHTML, 'UTF-8'), "\n";
echo html_entity_decode("&DoubleDot;&fjlig;&nvlt;&Tab;&NewLine;&comma;&uml;&apos;&QUOT;&AMP;&quot", ENT_QUOTES | ENT_HTML5, 'UTF-8'), "\n";
echo html_entity_decode("&DoubleDot;&fjlig;&apos;", ENT_QUOTES | ENT_XHTML, 'UTF-8'), "\n";
echo bin2hex(html_entity_decode("&DoubleDot;&fjlig;&nvlt;&euro;&hearts;", ENT_QUOTES | ENT_HTML5, 'ISO-8859-1')), "\n";
echo bin2hex(htmlentities("\xa8fj<,", ENT_QUOTES | ENT_HTML5, 'ISO-8859-1')), "\n";
echo html_entity_decode("&apos;&quot;", ENT_NOQUOTES | ENT_HTML5, 'UTF-8'), html_entity_decode("&apos;&QUOT;", ENT_COMPAT | ENT_HTML5, 'UTF-8'), "\n";
foreach (['UTF-8', 'ISO-8859-1'] as $cs) foreach ([ENT_NOQUOTES, ENT_COMPAT, ENT_QUOTES] as $q) foreach ([HTML_ENTITIES, HTML_SPECIALCHARS] as $t) foreach ([ENT_HTML5, ENT_HTML401, ENT_XHTML, ENT_XML1] as $d) {
  $tab = get_html_translation_table($t, $q | $d, $cs);
  echo "$cs $q $t $d ", count($tab), ' ', md5(serialize($tab)), "\n";
}
--EXPECT--
"'&amp;&semi;&num;&nvlt;&gt;&bne;&fjlig;&Tab;&NewLine;&colon;
"'&amp;&semi;&num;&nvlt;&gt;&bne;&fjlig;&Tab;&NewLine;&colon;
"'&amp;;#&lt;⃒&gt;=⃥fj	
:
&quot;'&amp;&semi;&num;&nvlt;&gt;&bne;&fjlig;&Tab;&NewLine;&colon;
&quot;'&amp;&semi;&num;&nvlt;&gt;&bne;&fjlig;&Tab;&NewLine;&colon;
&quot;'&amp;;#&lt;⃒&gt;=⃥fj	
:
&quot;&apos;&amp;&semi;&num;&nvlt;&gt;&bne;&fjlig;&Tab;&NewLine;&colon;
&quot;&apos;&amp;&semi;&num;&nvlt;&gt;&bne;&fjlig;&Tab;&NewLine;&colon;
&quot;&apos;&amp;;#&lt;⃒&gt;=⃥fj	
:
&amp; &nesim; &DoubleDot; &fjlig; &amp;bogus&semi; &#9;
&amp;DoubleDot; &amp;fjlig;
&uml;fj&lt;⃒
¨fj<⃒	
,¨'"&&quot
&DoubleDot;&fjlig;'
a826666a6c69673b266e766c743b266575726f3b266865617274733b
26446f75626c65446f743b26666a6c69673b266c743b26636f6d6d613b
&apos;&quot;&apos;"
UTF-8 0 1 48 1509 06b9ba3a2c244e145913853fe5578c64
UTF-8 0 1 0 251 251920be301c6ce47b26c655beb9b8db
UTF-8 0 1 32 251 251920be301c6ce47b26c655beb9b8db
UTF-8 0 1 16 3 ba66a30692ca09aec3e447db0f509fcd
UTF-8 0 0 48 3 ba66a30692ca09aec3e447db0f509fcd
UTF-8 0 0 0 3 ba66a30692ca09aec3e447db0f509fcd
UTF-8 0 0 32 3 ba66a30692ca09aec3e447db0f509fcd
UTF-8 0 0 16 3 ba66a30692ca09aec3e447db0f509fcd
UTF-8 2 1 48 1510 1d2ec3327598000581dae281b4f8c852
UTF-8 2 1 0 252 952a7602ac648147c23e58119bfbc952
UTF-8 2 1 32 252 952a7602ac648147c23e58119bfbc952
UTF-8 2 1 16 4 b682fa5f5b5a1af1792ac199ab063b21
UTF-8 2 0 48 4 b682fa5f5b5a1af1792ac199ab063b21
UTF-8 2 0 0 4 b682fa5f5b5a1af1792ac199ab063b21
UTF-8 2 0 32 4 b682fa5f5b5a1af1792ac199ab063b21
UTF-8 2 0 16 4 b682fa5f5b5a1af1792ac199ab063b21
UTF-8 3 1 48 1511 622c2e4e6b3102b086773ddd3735fb54
UTF-8 3 1 0 253 1ca0faafc69509297d049672567fd3c8
UTF-8 3 1 32 253 1ca0faafc69509297d049672567fd3c8
UTF-8 3 1 16 5 e84b67be5bb6cc3a46a6bfd115521146
UTF-8 3 0 48 5 e84b67be5bb6cc3a46a6bfd115521146
UTF-8 3 0 0 5 63f64479fd090d8467050d7aa1819da4
UTF-8 3 0 32 5 e84b67be5bb6cc3a46a6bfd115521146
UTF-8 3 0 16 5 e84b67be5bb6cc3a46a6bfd115521146
ISO-8859-1 0 1 48 130 9e73b62ab01c7b44aec495693fa4e6c2
ISO-8859-1 0 1 0 99 e2b3e2da0d35a08e8529f3508e360a61
ISO-8859-1 0 1 32 99 e2b3e2da0d35a08e8529f3508e360a61
ISO-8859-1 0 1 16 3 ba66a30692ca09aec3e447db0f509fcd
ISO-8859-1 0 0 48 3 ba66a30692ca09aec3e447db0f509fcd
ISO-8859-1 0 0 0 3 ba66a30692ca09aec3e447db0f509fcd
ISO-8859-1 0 0 32 3 ba66a30692ca09aec3e447db0f509fcd
ISO-8859-1 0 0 16 3 ba66a30692ca09aec3e447db0f509fcd
ISO-8859-1 2 1 48 131 1bd7d440b07bd18f85c62f44bafef4d5
ISO-8859-1 2 1 0 100 1b05d9c8d73e3cb58ee5804a8a00bbe1
ISO-8859-1 2 1 32 100 1b05d9c8d73e3cb58ee5804a8a00bbe1
ISO-8859-1 2 1 16 4 b682fa5f5b5a1af1792ac199ab063b21
ISO-8859-1 2 0 48 4 b682fa5f5b5a1af1792ac199ab063b21
ISO-8859-1 2 0 0 4 b682fa5f5b5a1af1792ac199ab063b21
ISO-8859-1 2 0 32 4 b682fa5f5b5a1af1792ac199ab063b21
ISO-8859-1 2 0 16 4 b682fa5f5b5a1af1792ac199ab063b21
ISO-8859-1 3 1 48 132 7e689003b16bd16e1c9aa05eaf93de60
ISO-8859-1 3 1 0 101 b3074222c4d7324a31f47ef90cd5438d
ISO-8859-1 3 1 32 101 b3074222c4d7324a31f47ef90cd5438d
ISO-8859-1 3 1 16 5 e84b67be5bb6cc3a46a6bfd115521146
ISO-8859-1 3 0 48 5 e84b67be5bb6cc3a46a6bfd115521146
ISO-8859-1 3 0 0 5 63f64479fd090d8467050d7aa1819da4
ISO-8859-1 3 0 32 5 e84b67be5bb6cc3a46a6bfd115521146
ISO-8859-1 3 0 16 5 e84b67be5bb6cc3a46a6bfd115521146
