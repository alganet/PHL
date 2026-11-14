--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_ereg's classes over Unicode are Oniguruma's
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
// \w and \p{Word} are Alphabetic, Mark, Nd and Pc plus the Latin-1 superscripts
// and fractions ([[:word:]] lacks those); alpha/upper/lower/space are the
// Unicode properties; alnum is Alphabetic and Nd; punct is P and S (\p{Punct}
// P alone); cntrl is Cc; graph takes private use and format characters
$chars = ["\u{301}", "\u{5c7}", "\u{a952}", "\u{d73}", "\u{b2}", "\u{bd}", "\u{2160}", "\u{2c0}", "\u{24b7}", "\u{32d6}",
    "\u{28ca}", '$', "\u{e000}", "\u{ad}", "\u{180e}", "\u{3000}", "\u{85}", "\u{663}", 'a', '_', '-'];
$classes = ['\w', '\W', '\p{Word}', '[[:word:]]', '[[:alpha:]]', '[[:alnum:]]', '[[:upper:]]', '[[:lower:]]', '[[:punct:]]',
    '\p{Punct}', '[[:graph:]]', '[[:print:]]', '[[:cntrl:]]', '[[:space:]]', '\s', '\S', '[[:digit:]]', '[\W]', '[[:^alnum:]]',
    '[^[:graph:]]', '[[:graph:]a]', '\p{^Alnum}'];
foreach ($chars as $c) {
    $row = '';
    foreach ($classes as $p) {
        $row .= (int)mb_ereg('^' . $p . '$', $c);
    }
    echo bin2hex($c), ' ', $row, "\n";
}
// \b follows that \w: a combining mark continues a word
var_dump(mb_ereg_replace('\b', '|', "e\u{301}t\u{e9} \u{b2}x"), mb_split('\W+', "a\u{301}b,c\u{2160}d e"));
foreach (['UTF-16LE', 'UCS-4'] as $e) {
    mb_regex_encoding($e);
    var_dump(mb_ereg(mb_convert_encoding('^\w+$', $e, 'UTF-8'), mb_convert_encoding("e\u{301}\u{b2}", $e, 'UTF-8')));
}
mb_regex_encoding('UTF-8');
?>
--EXPECT--
cc81 1011000000110001001011
d787 1011110000110001000010
eaa592 1011110000110001000010
e0b5b3 0100000000110001011011
c2b2 1010000000110001011011
c2bd 1010000000110001011011
e285a0 1011111000110001000010
cb80 1011110100110001000010
e292b7 1011111010110001000010
e38b96 0100000010110001011011
e2a38a 0100000010110001011011
24 0100000010110001011011
ee8080 0100000000110001011011
c2ad 0100000000110001011011
e1a08e 0100000000110001011011
e38080 0100000000010110011101
c285 0100000000001110011101
d9a3 1011010000110001100010
61 1011110100110001000010
5f 1011000011110001001011
2d 0100000011110001011011
string(16) "|été|| |²x||"
array(3) {
  [0]=>
  string(4) "áb"
  [1]=>
  string(5) "cⅠd"
  [2]=>
  string(1) "e"
}
bool(true)
bool(true)
