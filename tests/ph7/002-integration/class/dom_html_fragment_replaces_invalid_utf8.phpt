--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom innerHTML and outerHTML replace invalid UTF-8 in the markup they parse
--DESCRIPTION--
Markup set through innerHTML or outerHTML is decoded as UTF-8 before the
fragment parser reads it, as a whole document's is: each maximal ill-formed
sequence -- a stray byte, a truncated or overlong form, an encoded
surrogate -- becomes U+FFFD, so the tree never holds a raw invalid byte.
--FILE--
<?php
$inputs = ["a\xffb", "a\xe2\x82b", "a\xc0\xafb", "a\xed\xa0\x80b", "a\xf0\x90\x8d\x88b", "<i>\xfe</i>"];
foreach ($inputs as $in) {
    $dom = Dom\HTMLDocument::createFromString('<div></div><p>x</p>', LIBXML_NOERROR);
    $dom->body->firstChild->innerHTML = $in;
    $dom->body->lastChild->outerHTML = $in;
    echo bin2hex($in), " => ", bin2hex($dom->body->firstChild->textContent), " | ", bin2hex($dom->body->lastChild->textContent), "\n";
}

--EXPECT--
61ff62 => 61efbfbd62 | 61efbfbd62
61e28262 => 61efbfbd62 | 61efbfbd62
61c0af62 => 61efbfbdefbfbd62 | 61efbfbdefbfbd62
61eda08062 => 61efbfbdefbfbdefbfbd62 | 61efbfbdefbfbdefbfbd62
61f0908d8862 => 61f0908d8862 | 61f0908d8862
3c693efe3c2f693e => efbfbd | efbfbd
