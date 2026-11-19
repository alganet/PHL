--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
the HTML5 doctype states raise lexbor's twelve tokenizer diagnostics, the initial mode its bad-doctype error, every later mode its misplaced-doctype error, and whitespace after a NUL in the pre-body modes is kept
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
echo "== dt\n";
(function () {
$errs = [];
set_error_handler(function ($no, $str) use (&$errs) { if (strpos($str, 'tokenizer error') !== false) $errs[] = preg_replace('/^.*?tokenizer error /', '', preg_replace('/ in Entity, line: (\d+), column: ([\d-]+).*$/', ' $1:$2', $str)); return true; });
foreach ([
 '<!DOCTYPE>', '<!DOCTYPEhtml>', '<!DOCTYPE html PUBLIC>', '<!DOCTYPE html PUBLIC"x">', '<!DOCTYPE html PUBLIC "x"SYSTEM>', '<!DOCTYPE html SYSTEM>', '<!DOCTYPE html SYSTEM"y">',
 '<!DOCTYPE html PUBLIC "x" "y"z>', '<!DOCTYPE html bogus>', '<!DOCTYPE html PUBLIC x>', '<!DOCTYPE html SYSTEM x>', "<!DOCTYPE \x00>", "<!DOCTYPE h\x00t>", '<!DOCTYPE html PUBLIC "x>', '<!DOCTYPE html SYSTEM "y>', '<!DOCTYPE html PUBLIC "x" "y>',
 '<!DOCTYPE html PUBLIC "x""y">', "<!DOCTYPE html PUBLIC 'x''y'>", '<!DOCTYPE html PUBLIC "x" >', '<!DOCTYPE html PUBLIC "x" y>', '<!DOCTYPE html SYSTEM "y" z>', "<!DOCTYPE html PUBLIC \"a\x00b\">", '<!DOCTYPE', '<!DOCTYPE html', '<!DOCTYPE html PUBLIC "x', '<!DOCTYPE html PUBLIC', '<!DOCTYPE  >', '<!DOCTYPE html  SYSTEM  "y"  >', '<!doctype html public "x" system "y">', '<!DOCTYPE html PUBLICx>', '<!DOCTYPE html SYSTEMx "y">', '<!DOCTYPE html PUB>', "<!DOCTYPE\nhtml\nPUBLIC\n'x'\n'y'\nz>",
] as $i => $c) {
    $errs = [];
    $d = Dom\HTMLDocument::createFromString($c . '<p>');
    $dt = $d->doctype;
    echo $i, ' ', json_encode($c), "\n  ", $dt ? json_encode([$dt->name, $dt->publicId, $dt->systemId]) : 'no-doctype', ' ', $d->compatMode, "\n  ", implode(' | ', $errs), "\n";
}
})();
echo "== dm\n";
(function () {
$e=[]; set_error_handler(function($n,$s) use (&$e){ if (strpos($s,"doctype")!==false || strpos($s,"DOCTYPE")!==false) $e[] = preg_replace("/ in Entity, /"," ",preg_replace("/ in \\/.*/","",preg_replace("/^.*?\\(\\): /","",$s))); return true; });
foreach (["<!DOCTYPE html><!DOCTYPE html>","<!DOCTYPE html><html><!DOCTYPE html>","<!DOCTYPE html><head><!DOCTYPE html>","<!DOCTYPE html><head></head><!DOCTYPE html>","<!DOCTYPE html><body><!DOCTYPE html>","<!DOCTYPE html><table><!DOCTYPE html>","<!DOCTYPE html><table><tr><!DOCTYPE html>","<!DOCTYPE html><select><!DOCTYPE html>","<!DOCTYPE html><body></body><!DOCTYPE html>","<!DOCTYPE html><html></html><!DOCTYPE html>","<!DOCTYPE html><frameset><!DOCTYPE html>","<!DOCTYPE html><svg><!DOCTYPE html>","<!DOCTYPE html><template><!DOCTYPE html>","<!DOCTYPE html><table><caption><!DOCTYPE html>","<!DOCTYPE html><colgroup><!DOCTYPE html>","<!DOCTYPE html><head><noscript><!DOCTYPE html>","<!DOCTYPE html><textarea><!DOCTYPE html>","<!DOCTYPE html><frameset></frameset><!DOCTYPE html>","<!DOCTYPE html><frameset></frameset></html><!DOCTYPE html>"] as $s) { $e=[]; Dom\HTMLDocument::createFromString($s); echo json_encode($s)," ",implode("|",$e),"\n"; }
})();
echo "== bd\n";
(function () {
$e=[]; set_error_handler(function($n,$s) use (&$e){ $e[] = preg_replace("/ in \\/.*/","",preg_replace("/^.*?\\(\\): /","",$s)); return true; });
foreach (["<!DOCTYPE html>","<!DOCTYPE HTML>","<!DOCTYPE xhtml>","<!DOCTYPE html PUBLIC \"\">","<!DOCTYPE html SYSTEM \"about:legacy-compat\">","<!DOCTYPE html SYSTEM \"\">","<!DOCTYPE>","<!doctype html system \"ABOUT:legacy-compat\">","<p>x<!DOCTYPE html>","\n\n  <!DOCTYPE foo>"] as $s) { $e=[]; Dom\HTMLDocument::createFromString($s); echo json_encode($s)," ",implode("|",$e),"\n"; }
})();
echo "== nul\n";
(function () {
foreach (["<!DOCTYPE>\x00 ", "<!DOCTYPE html>\x00x", "\x00 a", "<!DOCTYPE html> \x00 <p>", "<!DOCTYPE html><html>\x00 "] as $s) { $d = Dom\HTMLDocument::createFromString($s, LIBXML_NOERROR); echo json_encode($s), " ", json_encode($d->saveHtml()), "\n"; }
})();
--EXPECT--
== dt
0 "<!DOCTYPE>"
  ["","",""] 
  missing-doctype-name 1:10
1 "<!DOCTYPEhtml>"
  ["html","",""] 
  missing-whitespace-before-doctype-name 1:10
2 "<!DOCTYPE html PUBLIC>"
  ["html","",""] 
  missing-doctype-public-identifier 1:22
3 "<!DOCTYPE html PUBLIC\"x\">"
  ["html","x",""] 
  missing-whitespace-after-doctype-public-keyword 1:22
4 "<!DOCTYPE html PUBLIC \"x\"SYSTEM>"
  ["html","x",""] 
  missing-quote-before-doctype-system-identifier 1:26
5 "<!DOCTYPE html SYSTEM>"
  ["html","",""] 
  missing-doctype-system-identifier 1:22
6 "<!DOCTYPE html SYSTEM\"y\">"
  ["html","","y"] 
  missing-whitespace-after-doctype-system-keyword 1:22
7 "<!DOCTYPE html PUBLIC \"x\" \"y\"z>"
  ["html","x","y"] 
  unexpected-character-after-doctype-system-identifier 1:30
8 "<!DOCTYPE html bogus>"
  ["html","",""] 
  invalid-character-sequence-after-doctype-name 1:16
9 "<!DOCTYPE html PUBLIC x>"
  ["html","",""] 
  missing-quote-before-doctype-public-identifier 1:23
10 "<!DOCTYPE html SYSTEM x>"
  ["html","",""] 
  missing-quote-before-doctype-system-identifier 1:23
11 "<!DOCTYPE \u0000>"
  ["\ufffd","",""] 
  unexpected-null-character 1:11
12 "<!DOCTYPE h\u0000t>"
  ["h\ufffdt","",""] 
  unexpected-null-character 1:12
13 "<!DOCTYPE html PUBLIC \"x>"
  ["html","x",""] 
  abrupt-doctype-public-identifier 1:25
14 "<!DOCTYPE html SYSTEM \"y>"
  ["html","","y"] 
  abrupt-doctype-system-identifier 1:25
15 "<!DOCTYPE html PUBLIC \"x\" \"y>"
  ["html","x","y"] 
  abrupt-doctype-system-identifier 1:29
16 "<!DOCTYPE html PUBLIC \"x\"\"y\">"
  ["html","x","y"] 
  missing-whitespace-between-doctype-public-and-system-identifiers 1:26
17 "<!DOCTYPE html PUBLIC 'x''y'>"
  ["html","x","y"] 
  missing-whitespace-between-doctype-public-and-system-identifiers 1:26
18 "<!DOCTYPE html PUBLIC \"x\" >"
  ["html","x",""] 
  
19 "<!DOCTYPE html PUBLIC \"x\" y>"
  ["html","x",""] 
  missing-quote-before-doctype-system-identifier 1:27
20 "<!DOCTYPE html SYSTEM \"y\" z>"
  ["html","","y"] 
  unexpected-character-after-doctype-system-identifier 1:27
21 "<!DOCTYPE html PUBLIC \"a\u0000b\">"
  ["html","a\ufffdb",""] 
  unexpected-null-character 1:25
22 "<!DOCTYPE"
  ["<p","",""] 
  missing-whitespace-before-doctype-name 1:10
23 "<!DOCTYPE html"
  ["html<p","",""] 
  
24 "<!DOCTYPE html PUBLIC \"x"
  ["html","x<p",""] 
  abrupt-doctype-public-identifier 1:27
25 "<!DOCTYPE html PUBLIC"
  ["html","",""] 
  missing-quote-before-doctype-public-identifier 1:22
26 "<!DOCTYPE  >"
  ["","",""] 
  missing-doctype-name 1:12
27 "<!DOCTYPE html  SYSTEM  \"y\"  >"
  ["html","","y"] 
  
28 "<!doctype html public \"x\" system \"y\">"
  ["html","x",""] 
  missing-quote-before-doctype-system-identifier 1:27
29 "<!DOCTYPE html PUBLICx>"
  ["html","",""] 
  missing-quote-before-doctype-public-identifier 1:22
30 "<!DOCTYPE html SYSTEMx \"y\">"
  ["html","",""] 
  missing-quote-before-doctype-system-identifier 1:22
31 "<!DOCTYPE html PUB>"
  ["html","",""] 
  invalid-character-sequence-after-doctype-name 1:16
32 "<!DOCTYPE\nhtml\nPUBLIC\n'x'\n'y'\nz>"
  ["html","x","y"] 
  unexpected-character-after-doctype-system-identifier 6:1
== dm
"<!DOCTYPE html><!DOCTYPE html>" tree error doctype-token-in-before-html-mode line: 1, column: 18-24
"<!DOCTYPE html><html><!DOCTYPE html>" tree error doctype-token-in-before-head-mode line: 1, column: 24-30
"<!DOCTYPE html><head><!DOCTYPE html>" tree error doctype-token-in-head-mode line: 1, column: 24-30
"<!DOCTYPE html><head><\/head><!DOCTYPE html>" tree error doctype-token-after-head-mode line: 1, column: 31-37
"<!DOCTYPE html><body><!DOCTYPE html>" tree error doctype-token-in-body-mode line: 1, column: 24-30
"<!DOCTYPE html><table><!DOCTYPE html>" tree error doctype-token-in-table-mode line: 1, column: 25-31
"<!DOCTYPE html><table><tr><!DOCTYPE html>" tree error doctype-token-in-table-mode line: 1, column: 29-35
"<!DOCTYPE html><select><!DOCTYPE html>" tree error doctype-token-in-body-mode line: 1, column: 26-32
"<!DOCTYPE html><body><\/body><!DOCTYPE html>" tree error doctype-token-after-body-mode line: 1, column: 31-37
"<!DOCTYPE html><html><\/html><!DOCTYPE html>" tree error doctype-token-in-body-mode line: 1, column: 31-37
"<!DOCTYPE html><frameset><!DOCTYPE html>" tree error doctype-token-in-frameset-mode line: 1, column: 28-34
"<!DOCTYPE html><svg><!DOCTYPE html>" tree error doctype-token-foreign-content-mode line: 1, column: 23-29
"<!DOCTYPE html><template><!DOCTYPE html>" tree error doctype-token-in-body-mode line: 1, column: 28-34
"<!DOCTYPE html><table><caption><!DOCTYPE html>" tree error doctype-token-in-body-mode line: 1, column: 34-40
"<!DOCTYPE html><colgroup><!DOCTYPE html>" tree error doctype-token-in-body-mode line: 1, column: 28-34
"<!DOCTYPE html><head><noscript><!DOCTYPE html>" tree error doctype-token-in-head-noscript-mode line: 1, column: 34-40
"<!DOCTYPE html><textarea><!DOCTYPE html>" 
"<!DOCTYPE html><frameset><\/frameset><!DOCTYPE html>" tree error doctype-token-after-frameset-mode line: 1, column: 39-45
"<!DOCTYPE html><frameset><\/frameset><\/html><!DOCTYPE html>" tree error doctype-token-in-body-mode line: 1, column: 46-52
== bd
"<!DOCTYPE html>" 
"<!DOCTYPE HTML>" 
"<!DOCTYPE xhtml>" tree error bad-doctype-token-in-initial-mode in Entity, line: 1, column: 3-9
"<!DOCTYPE html PUBLIC \"\">" 
"<!DOCTYPE html SYSTEM \"about:legacy-compat\">" 
"<!DOCTYPE html SYSTEM \"\">" 
"<!DOCTYPE>" tokenizer error missing-doctype-name in Entity, line: 1, column: 10|tree error bad-doctype-token-in-initial-mode in Entity, line: 1, column: 3-9
"<!doctype html system \"ABOUT:legacy-compat\">" tree error bad-doctype-token-in-initial-mode in Entity, line: 1, column: 3-9
"<p>x<!DOCTYPE html>" tree error unexpected-token-in-initial-mode in Entity, line: 1, column: 2|tree error doctype-token-in-body-mode in Entity, line: 1, column: 7-13
"\n\n  <!DOCTYPE foo>" tree error bad-doctype-token-in-initial-mode in Entity, line: 3, column: 5-11
== nul
"<!DOCTYPE>\u0000 " "<!DOCTYPE ><html><head><\/head><body> <\/body><\/html>"
"<!DOCTYPE html>\u0000x" "<!DOCTYPE html><html><head><\/head><body>x<\/body><\/html>"
"\u0000 a" "<html><head><\/head><body> a<\/body><\/html>"
"<!DOCTYPE html> \u0000 <p>" "<!DOCTYPE html><html><head><\/head><body> <p><\/p><\/body><\/html>"
"<!DOCTYPE html><html>\u0000 " "<!DOCTYPE html><html><head><\/head><body> <\/body><\/html>"
