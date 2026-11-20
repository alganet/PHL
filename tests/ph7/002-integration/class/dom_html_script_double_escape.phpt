--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Script data's escape states: a </script> inside a double-escaped <!--<script> does not end the element
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=E_ALL
--FILE--
<?php
foreach (["<script><!--<script></script>-->x</script>y", "<script><!--<script>a</script>b</script>c", "<script><!--x</script>y", "<script><!--<SCRIPT>a</SCRIPT>b-->c</script>d", "<script><!--<script >a</script >b--></script>z", "<script><!--<scripts></script>q", "<script><!--<script>--></script>w", "<script><!-- <script>-->a</script>b"] as $html) {
  $d = Dom\HTMLDocument::createFromString($html, LIBXML_NOERROR);
  $s = $d->getElementsByTagName('script');
  echo str_pad(json_encode($html), 60), " => ", $s->length, " ", json_encode($s[0]?->textContent), " body=", json_encode($d->body?->textContent), "\n";
}
foreach (["<script><!-->a</script>b", "<script><!--a--->b</script>c", "<script><!--<script>a", "<script><!--a", "<script><!--<script>\0x</script>\0y-->z</script>", "<script><!--<!--<script>a</script>b--></script>c", "<script><!--<script/>a</script>b--></script>c", "<script><!--<script>a</script >b--></script>c", "<script>a<!--b", "<script><!--<script>x-->y</script>z"] as $html) {
  echo "== ", addcslashes($html, "\0"), "\n";
  $d = Dom\HTMLDocument::createFromString($html);
  $s = $d->getElementsByTagName('script');
  echo "   ", json_encode($s[0]?->textContent), " body=", json_encode($d->body?->textContent), "\n";
}
--EXPECTF--
"<script><!--<script><\/script>-->x<\/script>y"              => 1 "<!--<script><\/script>-->x" body="y"
"<script><!--<script>a<\/script>b<\/script>c"                => 1 "<!--<script>a<\/script>b" body="c"
"<script><!--x<\/script>y"                                   => 1 "<!--x" body="y"
"<script><!--<SCRIPT>a<\/SCRIPT>b-->c<\/script>d"            => 1 "<!--<SCRIPT>a<\/SCRIPT>b-->c" body="d"
"<script><!--<script >a<\/script >b--><\/script>z"           => 1 "<!--<script >a<\/script >b-->" body="z"
"<script><!--<scripts><\/script>q"                           => 1 "<!--<scripts>" body="q"
"<script><!--<script>--><\/script>w"                         => 1 "<!--<script>-->" body="w"
"<script><!-- <script>-->a<\/script>b"                       => 1 "<!-- <script>-->a" body="b"
== <script><!-->a</script>b

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-7 in %s on line 9
   "<!-->a" body="b"
== <script><!--a--->b</script>c

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-7 in %s on line 9
   "<!--a--->b" body="c"
== <script><!--<script>a

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-7 in %s on line 9
   "<!--<script>a" body=""
== <script><!--a

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-7 in %s on line 9
   "<!--a" body=""
== <script><!--<script>\000x</script>\000y-->z</script>

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 21 in %s on line 9

Warning: Dom\HTMLDocument::createFromString(): tokenizer error unexpected-null-character in Entity, line: 1, column: 32 in %s on line 9

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-7 in %s on line 9
   "<!--<script>\ufffdx<\/script>\ufffdy-->z" body=""
== <script><!--<!--<script>a</script>b--></script>c

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-7 in %s on line 9
   "<!--<!--<script>a<\/script>b-->" body="c"
== <script><!--<script/>a</script>b--></script>c

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-7 in %s on line 9
   "<!--<script\/>a<\/script>b-->" body="c"
== <script><!--<script>a</script >b--></script>c

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-7 in %s on line 9
   "<!--<script>a<\/script >b-->" body="c"
== <script>a<!--b

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-7 in %s on line 9
   "a<!--b" body=""
== <script><!--<script>x-->y</script>z

Warning: Dom\HTMLDocument::createFromString(): tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2-7 in %s on line 9
   "<!--<script>x-->y" body="z"
