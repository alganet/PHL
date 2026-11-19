--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
the HTML5 tokenizer decodes the HTML Standard's 2231 named character references by longest match -- legacy names without a semicolon, two-code-point names, the attribute rule -- with php's missing-semicolon and unknown-name diagnostics
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
set_error_handler(function ($no, $str) { echo "  [", preg_replace('/ in Entity, /', ' @ ', preg_replace('/^.*?\(\): /', '', $str)), "]\n"; return true; });
foreach ([
    '<p>a &amp b</p>',
    '<p>&notin; &notit; &not;</p>',
    '<p title="?a=1&copy=2&copy;x&copyz">x</p>',
    '<p>&apos; &NewLine; &Bfr; &nbsp &nbspx</p>',
    '<p>&zz; &amp;</p>',
    '<p>&ngE; &acE; &CounterClockwiseContourIntegral; &fjlig;</p>',
    '<p title="&amp&lt=">x</p>',
    '<p>&AMP; &AMP &Aacute &aacute;x &rarr;&Rarr;&RightArrow; &hellip;&check;&bigstar;</p>',
    '<p title="&apos;&quot&gt&ltx">y</p>',
] as $src) {
    echo $src, "\n";
    $d = Dom\HTMLDocument::createFromString($src);
    echo '  ', bin2hex($d->body->innerHTML), "\n  ", $d->body->innerHTML, "\n";
}
--EXPECT--
<p>a &amp b</p>
  [tokenizer error missing-semicolon-after-character-reference @ line: 1, column: 10]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703e612026616d703b20623c2f703e
  <p>a &amp; b</p>
<p>&notin; &notit; &not;</p>
  [tokenizer error missing-semicolon-after-character-reference @ line: 1, column: 17]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703ee2888920c2ac69743b20c2ac3c2f703e
  <p>∉ ¬it; ¬</p>
<p title="?a=1&copy=2&copy;x&copyz">x</p>
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c70207469746c653d223f613d3126616d703b636f70793d32c2a97826616d703b636f70797a223e783c2f703e
  <p title="?a=1&amp;copy=2©x&amp;copyz">x</p>
<p>&apos; &NewLine; &Bfr; &nbsp &nbspx</p>
  [tokenizer error missing-semicolon-after-character-reference @ line: 1, column: 32]
  [tokenizer error missing-semicolon-after-character-reference @ line: 1, column: 38]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703e27200a20f09d948520266e6273703b20266e6273703b783c2f703e
  <p>' 
 𝔅 &nbsp; &nbsp;x</p>
<p>&zz; &amp;</p>
  [tokenizer error unknown-named-character-reference @ line: 1, column: 7]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703e26616d703b7a7a3b2026616d703b3c2f703e
  <p>&amp;zz; &amp;</p>
<p>&ngE; &acE; &CounterClockwiseContourIntegral; &fjlig;</p>
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703ee289a7ccb820e288beccb320e288b320666a3c2f703e
  <p>≧̸ ∾̳ ∳ fj</p>
<p title="&amp&lt=">x</p>
  [tokenizer error missing-semicolon-after-character-reference @ line: 1, column: 15]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c70207469746c653d2226616d703b26616d703b6c743d223e783c2f703e
  <p title="&amp;&amp;lt=">x</p>
<p>&AMP; &AMP &Aacute &aacute;x &rarr;&Rarr;&RightArrow; &hellip;&check;&bigstar;</p>
  [tokenizer error missing-semicolon-after-character-reference @ line: 1, column: 14]
  [tokenizer error missing-semicolon-after-character-reference @ line: 1, column: 22]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703e26616d703b2026616d703b20c38120c3a17820e28692e286a0e2869220e280a6e29c93e298853c2f703e
  <p>&amp; &amp; Á áx →↠→ …✓★</p>
<p title="&apos;&quot&gt&ltx">y</p>
  [tokenizer error missing-semicolon-after-character-reference @ line: 1, column: 22]
  [tokenizer error missing-semicolon-after-character-reference @ line: 1, column: 25]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c70207469746c653d22272671756f743b3e26616d703b6c7478223e793c2f703e
  <p title="'&quot;>&amp;ltx">y</p>
