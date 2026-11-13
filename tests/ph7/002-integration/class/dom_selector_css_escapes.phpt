--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A selector's CSS escapes are decoded, hex form included
--DESCRIPTION--
A backslash and one to six hex digits (and the one whitespace after them) is a
code point to the CSS tokenizer -- `.\31 23` is the class `123`, `#a\3A b` the
id `a:b`, `l\69` the type `li` -- with U+FFFD for zero, a surrogate, a code
point past U+10FFFF or a backslash at the end of the input. Here the hex form
was read as its own bytes, so none of those matched, `.\31 23` was refused at
`23`, and An+B and `of` written with an escape were not recognised. A refusal
names an identifier decoded (`\32 n` is the identifier `2n`).
--FILE--
<?php
$d = Dom\HTMLDocument::createFromString('<ul><li class="123" id="a:b">1</li><li class="x y" data-k="é">2</li><li class="é" id="#">3</li><li class="a b">4</li><li class="--">5</li></ul>', LIBXML_NOERROR);
function t($d, $s) { try { $r = $d->querySelectorAll($s); $t = []; foreach ($r as $e) $t[] = $e->textContent; echo "$s: ", implode(',', $t), "\n"; } catch (Throwable $e) { echo "$s: ", $e->getMessage(), "\n"; } }
foreach (['.\31 23', '.\31 23, .x', '#a\:b', '#a\3A b', '#a\00003Ab', '.\E9', '.\e9 ', '.\0000e9', '#\#', '.\-\-', '.--', '[data-k="\E9"]', '[data-k=\E9]', '[data-k="\E9', 'l\69', '\6C i', '.\78', '.\0', '.\110000', '.\D800', 'li.\61\20 b', '.a\ b', 'li:nth-child(\32 n)', 'li:nth-child(n o\66  .x)', 'li:nth-child(\6e +1)', 'li:nth-child(2\6e )', 'li:nth-child(-\6e +3)', 'li:is(.\31 23)', '.\31 23\\', ':\66 oo', '::\62 efore', '.\31 23!', "[data-k=\"\\\ny\"]", '\31 23', 'li:not(.\31 23)', 'li:has(\#)'] as $s) {
  t($d, $s);
}

--EXPECT--
.\31 23: 1
.\31 23, .x: 1,2
#a\:b: 1
#a\3A b: 1
#a\00003Ab: 1
.\E9: 3
.\e9 : 3
.\0000e9: 3
#\#: 3
.\-\-: 5
.--: 5
[data-k="\E9"]: 2
[data-k=\E9]: 2
[data-k="\E9: Invalid selector (Selectors. Unexpected token: END-OF-FILE)
l\69: 1,2,3,4,5
\6C i: 1,2,3,4,5
.\78: 2
.\0: 
.\110000: 
.\D800: 
li.\61\20 b: 
.a\ b: 
li:nth-child(\32 n): Invalid selector (Selectors. Unexpected token: 2n)
li:nth-child(n o\66  .x): 2
li:nth-child(\6e +1): 1,2,3,4,5
li:nth-child(2\6e ): 2,4
li:nth-child(-\6e +3): 1,2,3
li:is(.\31 23): 1
.\31 23\: 
:\66 oo: Invalid selector (Selectors. Unexpected token: foo)
::\62 efore: Invalid selector (Selectors. Not supported: before)
.\31 23!: Invalid selector (Selectors. Unexpected token: !)
[data-k="\
y"]: 
\31 23: 
li:not(.\31 23): 2,3,4,5
li:has(\#): 
