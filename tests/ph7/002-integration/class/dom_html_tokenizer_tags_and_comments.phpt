--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
the HTML5 tokenizer's tag, attribute and comment states: a tag cut off by the end of the input is no tag, </> is nothing, a leading = is part of an attribute name, comments close as the spec's states close them, and lexbor's diagnostics are raised at its columns
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
$errs = [];
set_error_handler(function ($no, $str) use (&$errs) { if (strpos($str, 'tokenizer error') !== false) $errs[] = preg_replace('/^.*?tokenizer error /', '', preg_replace('/ in Entity, line: (\d+), column: ([\d-]+).*$/', ' $1:$2', $str)); return true; });
foreach ([
 '<>x', '</>', '</ x>', '<1>', '<<a>', '<abc de="1"fg="2">', "<a b='1'c>", '<ab "cd" e>', "<a 'b>", '<a <b>', '<abcd e=x"y>', '<abc de="1"/fg>', '<abc/ de>', '</abcd efg>', '</abcd/>', '<abc   =de>', '<a b=>', '<a b=  >',
 "<abc\x00def ghi=\"\x00\" j\x00k=1>", '<!-->', '<!--->', '<!-- abc --!>z', '<!-- ab <!-- cd <!-- -->', '<!--<!---->', '<!--<!-->', "<!--\x00-->", '<p><![CDATA[x]]>',
 '<a', '<a b', '<a b="', '<a b=x', '<a/', '<!', 'abc<!', "x<1b<!", '<!-', '<![CD', '<!--a-', '&amp', '&#65', "<?x\x00y>",
] as $i => $c) {
    $errs = [];
    $d = Dom\HTMLDocument::createFromString('<body>' . $c);
    echo $i, ' ', json_encode($c), "\n  ", $d->body->innerHTML, "\n  ", implode(' | ', $errs), "\n";
}
--EXPECT--
0 "<>x"
  &lt;&gt;x
  invalid-first-character-of-tag-name 1:8
1 "<\/>"
  
  missing-end-tag-name 1:9
2 "<\/ x>"
  <!-- x-->
  invalid-first-character-of-tag-name 1:9
3 "<1>"
  &lt;1&gt;
  invalid-first-character-of-tag-name 1:8
4 "<<a>"
  &lt;<a></a>
  invalid-first-character-of-tag-name 1:8
5 "<abc de=\"1\"fg=\"2\">"
  <abc de="1" fg="2"></abc>
  missing-whitespace-between-attributes 1:18
6 "<a b='1'c>"
  <a b="1" c=""></a>
  missing-whitespace-between-attributes 1:15
7 "<ab \"cd\" e>"
  <ab "cd"="" e=""></ab>
  unexpected-character-in-attribute-name 1:11 | unexpected-character-in-attribute-name 1:14
8 "<a 'b>"
  <a 'b=""></a>
  unexpected-character-in-attribute-name 1:10
9 "<a <b>"
  <a <b=""></a>
  unexpected-character-in-attribute-name 1:10
10 "<abcd e=x\"y>"
  <abcd e="x&quot;y"></abcd>
  unexpected-character-in-unquoted-attribute-value 1:12
11 "<abc de=\"1\"\/fg>"
  <abc de="1" fg=""></abc>
  unexpected-solidus-in-tag 1:19
12 "<abc\/ de>"
  <abc de=""></abc>
  unexpected-solidus-in-tag 1:12
13 "<\/abcd efg>"
  
  end-tag-with-attributes 1:14
14 "<\/abcd\/>"
  
  end-tag-with-trailing-solidus 1:13
15 "<abc   =de>"
  <abc =de=""></abc>
  unexpected-equals-sign-before-attribute-name 1:14
16 "<a b=>"
  <a b=""></a>
  missing-attribute-value 1:12
17 "<a b=  >"
  <a b=""></a>
  missing-attribute-value 1:14
18 "<abc\u0000def ghi=\"\u0000\" j\u0000k=1>"
  <abc�def ghi="�" j�k="1"></abc�def>
  unexpected-null-character 1:11 | unexpected-null-character 1:21 | unexpected-null-character 1:25
19 "<!-->"
  <!---->
  abrupt-closing-of-empty-comment 1:11
20 "<!--->"
  <!---->
  abrupt-closing-of-empty-comment 1:12
21 "<!-- abc --!>z"
  <!-- abc -->z
  incorrectly-closed-comment 1:19
22 "<!-- ab <!-- cd <!-- -->"
  <!-- ab <!-- cd <!-- -->
  nested-comment 1:19 | nested-comment 1:27
23 "<!--<!---->"
  <!--<!---->
  nested-comment 1:15
24 "<!--<!-->"
  <!--<!-->
  
25 "<!--\u0000-->"
  <!--�-->
  unexpected-null-character 1:11
26 "<p><![CDATA[x]]>"
  <p><!--[CDATA[x]]--></p>
  cdata-in-html-content 1:12
27 "<a"
  
  
28 "<a b"
  
  
29 "<a b=\""
  
  
30 "<a b=x"
  
  
31 "<a\/"
  
  
32 "<!"
  <!---->
  
33 "abc<!"
  abc<!--abc-->
  
34 "x<1b<!"
  x&lt;1b<!--x<1b-->
  invalid-first-character-of-tag-name 1:9
35 "<!-"
  <!----->
  
36 "<![CD"
  <!---->
  
37 "<!--a-"
  <!--a-->
  
38 "&amp"
  &amp;
  
39 "&#65"
  A
  
40 "<?x\u0000y>"
  <!--?x�y-->
  unexpected-question-mark-instead-of-tag-name 1:8 | unexpected-null-character 1:10
