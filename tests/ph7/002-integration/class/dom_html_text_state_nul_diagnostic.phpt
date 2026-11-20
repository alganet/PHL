--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A NUL in an RCDATA, RAWTEXT, script data or PLAINTEXT state raises its own unexpected-null-character
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=E_ALL
--FILE--
<?php
foreach (["<title>a\0b</title>", "<textarea>x\0y</textarea>", "<style>s\0t</style>", "<script>u\0v</script>", "<xmp>w\0z</xmp>", "<title>\0</title>", "<textarea>\0\0</textarea>", "<plaintext>a\0b", "<iframe>c\0d</iframe>", "<noembed>e\0</noembed>", "<noframes>\0f</noframes>", "<title>&amp;\0&lt;</title>"] as $html) {
  echo bin2hex($html), "\n";
  $d = Dom\HTMLDocument::createFromString($html);
  echo "  text: ", bin2hex($d->documentElement->textContent), "\n";
}
--EXPECTF--
3c7469746c653e6100623c2f7469746c653e

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 9 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-6 in %s on line 4
  text: 61efbfbd62
3c74657874617265613e7800793c2f74657874617265613e

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 12 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-9 in %s on line 4
  text: 78efbfbd79
3c7374796c653e7300743c2f7374796c653e

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 9 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-6 in %s on line 4
  text: 73efbfbd74
3c7363726970743e7500763c2f7363726970743e

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 10 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-7 in %s on line 4
  text: 75efbfbd76
3c786d703e77007a3c2f786d703e

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 7 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-4 in %s on line 4
  text: 77efbfbd7a
3c7469746c653e003c2f7469746c653e

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 8 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-6 in %s on line 4
  text: efbfbd
3c74657874617265613e00003c2f74657874617265613e

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 11 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 12 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-9 in %s on line 4
  text: efbfbdefbfbd
3c706c61696e746578743e610062

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 13 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-10 in %s on line 4
  text: 61efbfbd62
3c696672616d653e6300643c2f696672616d653e

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 10 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-7 in %s on line 4
  text: 63efbfbd64
3c6e6f656d6265643e65003c2f6e6f656d6265643e

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 11 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-8 in %s on line 4
  text: 65efbfbd
3c6e6f6672616d65733e00663c2f6e6f6672616d65733e

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 11 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-9 in %s on line 4
  text: efbfbd66
3c7469746c653e26616d703b00266c743b3c2f7469746c653e

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 13 in %s on line 4

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-6 in %s on line 4
  text: 26efbfbd3c
