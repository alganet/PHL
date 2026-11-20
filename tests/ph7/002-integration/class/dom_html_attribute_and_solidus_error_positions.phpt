--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Where lexbor places an unquoted value's bad character, an end tag's attributes and its trailing solidus
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=E_ALL
--FILE--
<?php
foreach (["<p a=b\"c>", "<p a=b'c>", "<p a=b<c>", "<p a=b=c>", "<p a=b`c>", "<p a=bb\"\"c>", "<p x=1 a=b\"c>", "<p\na=b\"c>", "<p a=é\"c>", "<p a=&amp;\"c>", "</p a=b>", "</p a>", "</p a=\"b\" c>", "</p\na=b>", "</p />", "</p/>", "</p a=b/>", "</p\n/>", "<div></div x>", "<div></div x=1 y>", "<div\n\nclass=a\"b>", "<p a=b\"c d=e'f>", "<SPAN a=b<c>", "</div \n />", "<br a=b\"c/>", "\n<p a=b=c>", "<div></div\nx/>", "</p a/>", "</p a b/>", "</p a=\"b\"/>", "</p a='b' c/>", "</p a b=c/>", "</p\na\n/>"] as $html) {
  echo "== ", json_encode($html), "\n";
  Dom\HTMLDocument::createFromString("<!DOCTYPE html>" . $html);
}
--EXPECTF--
== "<p a=b\"c>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-character-in-unquoted-attribute-value in Entity, line: 1, column: 18 in %s on line 4
== "<p a=b'c>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-character-in-unquoted-attribute-value in Entity, line: 1, column: 18 in %s on line 4
== "<p a=b<c>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-character-in-unquoted-attribute-value in Entity, line: 1, column: 18 in %s on line 4
== "<p a=b=c>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-character-in-unquoted-attribute-value in Entity, line: 1, column: 18 in %s on line 4
== "<p a=b`c>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-character-in-unquoted-attribute-value in Entity, line: 1, column: 18 in %s on line 4
== "<p a=bb\"\"c>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-character-in-unquoted-attribute-value in Entity, line: 1, column: 18 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-character-in-unquoted-attribute-value in Entity, line: 1, column: 18 in %s on line 4
== "<p x=1 a=b\"c>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-character-in-unquoted-attribute-value in Entity, line: 1, column: 18 in %s on line 4
== "<p\na=b\"c>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-character-in-unquoted-attribute-value in Entity, line: 1, column: 18 in %s on line 4
== "<p a=\u00e9\"c>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-character-in-unquoted-attribute-value in Entity, line: 1, column: 18 in %s on line 4
== "<p a=&amp;\"c>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-character-in-unquoted-attribute-value in Entity, line: 1, column: 18 in %s on line 4
== "<\/p a=b>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-attributes in Entity, line: 1, column: 20 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token-in-before-html-mode in Entity, line: 1, column: 18 in %s on line 4
== "<\/p a>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-attributes in Entity, line: 1, column: 20 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token-in-before-html-mode in Entity, line: 1, column: 18 in %s on line 4
== "<\/p a=\"b\" c>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-attributes in Entity, line: 1, column: 26 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token-in-before-html-mode in Entity, line: 1, column: 18 in %s on line 4
== "<\/p\na=b>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-attributes in Entity, line: 2, column: 1 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token-in-before-html-mode in Entity, line: 1, column: 18 in %s on line 4
== "<\/p \/>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-trailing-solidus in Entity, line: 1, column: 19 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token-in-before-html-mode in Entity, line: 1, column: 18 in %s on line 4
== "<\/p\/>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-trailing-solidus in Entity, line: 1, column: 19 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token-in-before-html-mode in Entity, line: 1, column: 18 in %s on line 4
== "<\/p a=b\/>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-attributes in Entity, line: 1, column: 20 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token-in-before-html-mode in Entity, line: 1, column: 18 in %s on line 4
== "<\/p\n\/>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-trailing-solidus in Entity, line: 1, column: 19 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token-in-before-html-mode in Entity, line: 1, column: 18 in %s on line 4
== "<div><\/div x>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-attributes in Entity, line: 1, column: 27 in %s on line 4
== "<div><\/div x=1 y>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-attributes in Entity, line: 1, column: 31 in %s on line 4
== "<div\n\nclass=a\"b>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-character-in-unquoted-attribute-value in Entity, line: 1, column: 20 in %s on line 4
== "<p a=b\"c d=e'f>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-character-in-unquoted-attribute-value in Entity, line: 1, column: 18 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-character-in-unquoted-attribute-value in Entity, line: 1, column: 18 in %s on line 4
== "<SPAN a=b<c>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-character-in-unquoted-attribute-value in Entity, line: 1, column: 21 in %s on line 4
== "<\/div \n \/>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-trailing-solidus in Entity, line: 1, column: 21 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token-in-before-html-mode in Entity, line: 1, column: 18-20 in %s on line 4
== "<br a=b\"c\/>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-character-in-unquoted-attribute-value in Entity, line: 1, column: 19 in %s on line 4
== "\n<p a=b=c>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-character-in-unquoted-attribute-value in Entity, line: 2, column: 3 in %s on line 4
== "<div><\/div\nx\/>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-attributes in Entity, line: 2, column: 1 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-trailing-solidus in Entity, line: 2, column: 1 in %s on line 4
== "<\/p a\/>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-attributes in Entity, line: 1, column: 20 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-trailing-solidus in Entity, line: 1, column: 20 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token-in-before-html-mode in Entity, line: 1, column: 18 in %s on line 4
== "<\/p a b\/>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-attributes in Entity, line: 1, column: 22 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-trailing-solidus in Entity, line: 1, column: 22 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token-in-before-html-mode in Entity, line: 1, column: 18 in %s on line 4
== "<\/p a=\"b\"\/>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-attributes in Entity, line: 1, column: 20 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-trailing-solidus in Entity, line: 1, column: 20 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token-in-before-html-mode in Entity, line: 1, column: 18 in %s on line 4
== "<\/p a='b' c\/>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-attributes in Entity, line: 1, column: 26 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-trailing-solidus in Entity, line: 1, column: 26 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token-in-before-html-mode in Entity, line: 1, column: 18 in %s on line 4
== "<\/p a b=c\/>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-attributes in Entity, line: 1, column: 22 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token-in-before-html-mode in Entity, line: 1, column: 18 in %s on line 4
== "<\/p\na\n\/>"

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-attributes in Entity, line: 2, column: 1 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tokenizer error end-tag-with-trailing-solidus in Entity, line: 2, column: 1 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-closed-token-in-before-html-mode in Entity, line: 1, column: 18 in %s on line 4
