--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
the HTML5 tokenizer reports php's numeric character reference diagnostics -- no digits, a missing semicolon, and the null, out-of-range, surrogate, noncharacter and control values -- at lexbor's columns
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
set_error_handler(function ($no, $str) { echo "  [", preg_replace('/ in Entity, /', ' @ ', preg_replace('/^.*?\(\): /', '', $str)), "]\n"; return true; });
foreach (['<p>&#0;</p>', '<p>&#65</p>', '<p>&#x41 z</p>', '<p>&#;</p>', '<p>&#x;</p>', '<p>&#xZ</p>', '<p>&#xD800;</p>', '<p>&#x110000;</p>', '<p>&#99999999999;</p>', '<p>&#xFDD0;</p>', '<p>&#xFFFE;</p>', '<p>&#x80;</p>', '<p>&#x81;</p>', '<p>&#x9F;</p>', '<p>&#13;</p>', '<p>&#1;</p>', '<p>&#x7F;</p>', '<p>&#9;</p>', '<p title="&#0;&#x80&#65x">x</p>', '<p>&#0000000065;</p>', '<p>&#x0;&#X41;</p>'] as $src) {
    echo $src, "\n";
    $d = Dom\HTMLDocument::createFromString($src);
    echo '  ', bin2hex($d->body->innerHTML), "\n";
}
--EXPECT--
<p>&#0;</p>
  [tokenizer error null-character-reference @ line: 1, column: 5]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703eefbfbd3c2f703e
<p>&#65</p>
  [tokenizer error missing-semicolon-after-character-reference @ line: 1, column: 8]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703e413c2f703e
<p>&#x41 z</p>
  [tokenizer error missing-semicolon-after-character-reference @ line: 1, column: 9]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703e41207a3c2f703e
<p>&#;</p>
  [tokenizer error absence-of-digits-in-numeric-character-reference @ line: 1, column: 6]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703e26616d703b233b3c2f703e
<p>&#x;</p>
  [tokenizer error absence-of-digits-in-numeric-character-reference @ line: 1, column: 7]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703e26616d703b23783b3c2f703e
<p>&#xZ</p>
  [tokenizer error absence-of-digits-in-numeric-character-reference @ line: 1, column: 7]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703e26616d703b23785a3c2f703e
<p>&#xD800;</p>
  [tokenizer error surrogate-character-reference @ line: 1, column: 5]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703eefbfbd3c2f703e
<p>&#x110000;</p>
  [tokenizer error character-reference-outside-unicode-range @ line: 1, column: 5]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703eefbfbd3c2f703e
<p>&#99999999999;</p>
  [tokenizer error character-reference-outside-unicode-range @ line: 1, column: 5]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703eefbfbd3c2f703e
<p>&#xFDD0;</p>
  [tokenizer error noncharacter-character-reference @ line: 1, column: 5]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703eefb7903c2f703e
<p>&#xFFFE;</p>
  [tokenizer error noncharacter-character-reference @ line: 1, column: 5]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703eefbfbe3c2f703e
<p>&#x80;</p>
  [tokenizer error control-character-reference @ line: 1, column: 5]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703ee282ac3c2f703e
<p>&#x81;</p>
  [tokenizer error control-character-reference @ line: 1, column: 5]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703ec2813c2f703e
<p>&#x9F;</p>
  [tokenizer error control-character-reference @ line: 1, column: 5]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703ec5b83c2f703e
<p>&#13;</p>
  [tokenizer error control-character-reference @ line: 1, column: 5]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703e0d3c2f703e
<p>&#1;</p>
  [tokenizer error control-character-reference @ line: 1, column: 5]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703e013c2f703e
<p>&#x7F;</p>
  [tokenizer error control-character-reference @ line: 1, column: 5]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703e7f3c2f703e
<p>&#9;</p>
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703e093c2f703e
<p title="&#0;&#x80&#65x">x</p>
  [tokenizer error null-character-reference @ line: 1, column: 12]
  [tokenizer error missing-semicolon-after-character-reference @ line: 1, column: 20]
  [tokenizer error control-character-reference @ line: 1, column: 20]
  [tokenizer error missing-semicolon-after-character-reference @ line: 1, column: 24]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c70207469746c653d22efbfbde282ac4178223e783c2f703e
<p>&#0000000065;</p>
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703e413c2f703e
<p>&#x0;&#X41;</p>
  [tokenizer error null-character-reference @ line: 1, column: 5]
  [tree error unexpected-token-in-initial-mode @ line: 1, column: 2]
  3c703eefbfbd413c2f703e
