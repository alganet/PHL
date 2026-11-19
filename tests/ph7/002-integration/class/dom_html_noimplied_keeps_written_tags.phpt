--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument with LIBXML_HTML_NOIMPLIED: the full tree is built and only the html, head and body the source did not write are taken out
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
foreach (["", "foobarbaz", "<p>foo</p>", "<body><p>foo</p></body>", "<title>x</title><p>foo</p>",
    "<!-- bar --><head><title>x</title><!-- foo --></head><p>foo</p><!-- bar -->",
    "<head><title>x</title></head><body><p>foo</p></body>", "<html>foobar</html>",
    "<html><!-- foo --><title>a</title><p>foo</p></html><!-- bar -->", "<html><!-- foo --><body>hi</body></html>",
    "<html><head><title>x</title></head><!-- foo --><body><p>foo</p></body></html>",
    "<!-- start --><body><head><html>foo</html></head></body><!-- end -->",
    "<html lang=en><head><meta charset=utf-8></head><body class=b>t</body></html>",
    "<frameset><frame></frameset>", "<svg><g/></svg>t", "<template><td>a</td></template>", "  <p>lead</p>"] as $s) {
    $d = Dom\HTMLDocument::createFromString($s, LIBXML_HTML_NOIMPLIED | LIBXML_NOERROR);
    echo json_encode($s), "\n  html: ", $d->saveHtml(), "\n  xml:  ", $d->saveXml(), "\n";
}

set_error_handler(function ($n, $m) {
    echo "  warning: ", preg_replace('/^.*?\): /', '', $m), "\n";
    return true;
});
/* php keeps libxml's silence about a missing doctype -- on the first line. */
foreach (["<p>a</p>", "\n<p>a</p>", "</p>x"] as $s) {
    echo json_encode($s), "\n";
    $d = Dom\HTMLDocument::createFromString($s, LIBXML_HTML_NOIMPLIED);
    echo "  => ", $d->saveHtml(), "\n";
}
--EXPECT--
""
  html: 
  xml:  <?xml version="1.0" encoding="UTF-8" standalone="yes"?>

"foobarbaz"
  html: foobarbaz
  xml:  <?xml version="1.0" encoding="UTF-8" standalone="yes"?>
foobarbaz
"<p>foo<\/p>"
  html: <p>foo</p>
  xml:  <?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<p xmlns="http://www.w3.org/1999/xhtml">foo</p>
"<body><p>foo<\/p><\/body>"
  html: <body><p>foo</p></body>
  xml:  <?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<body xmlns="http://www.w3.org/1999/xhtml"><p>foo</p></body>
"<title>x<\/title><p>foo<\/p>"
  html: <title>x</title><p>foo</p>
  xml:  <?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<title xmlns="http://www.w3.org/1999/xhtml">x</title><p xmlns="http://www.w3.org/1999/xhtml">foo</p>
"<!-- bar --><head><title>x<\/title><!-- foo --><\/head><p>foo<\/p><!-- bar -->"
  html: <!-- bar --><head><title>x</title><!-- foo --></head><p>foo</p><!-- bar -->
  xml:  <?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<!-- bar --><head xmlns="http://www.w3.org/1999/xhtml"><title>x</title><!-- foo --></head><p xmlns="http://www.w3.org/1999/xhtml">foo</p><!-- bar -->
"<head><title>x<\/title><\/head><body><p>foo<\/p><\/body>"
  html: <head><title>x</title></head><body><p>foo</p></body>
  xml:  <?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<head xmlns="http://www.w3.org/1999/xhtml"><title>x</title></head><body xmlns="http://www.w3.org/1999/xhtml"><p>foo</p></body>
"<html>foobar<\/html>"
  html: <html>foobar</html>
  xml:  <?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<html xmlns="http://www.w3.org/1999/xhtml">foobar</html>
"<html><!-- foo --><title>a<\/title><p>foo<\/p><\/html><!-- bar -->"
  html: <html><!-- foo --><title>a</title><p>foo</p></html><!-- bar -->
  xml:  <?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<html xmlns="http://www.w3.org/1999/xhtml"><!-- foo --><title>a</title><p>foo</p></html><!-- bar -->
"<html><!-- foo --><body>hi<\/body><\/html>"
  html: <html><!-- foo --><body>hi</body></html>
  xml:  <?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<html xmlns="http://www.w3.org/1999/xhtml"><!-- foo --><body>hi</body></html>
"<html><head><title>x<\/title><\/head><!-- foo --><body><p>foo<\/p><\/body><\/html>"
  html: <html><head><title>x</title></head><!-- foo --><body><p>foo</p></body></html>
  xml:  <?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<html xmlns="http://www.w3.org/1999/xhtml"><head><title>x</title></head><!-- foo --><body><p>foo</p></body></html>
"<!-- start --><body><head><html>foo<\/html><\/head><\/body><!-- end -->"
  html: <!-- start --><body>foo</body><!-- end -->
  xml:  <?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<!-- start --><body xmlns="http://www.w3.org/1999/xhtml">foo</body><!-- end -->
"<html lang=en><head><meta charset=utf-8><\/head><body class=b>t<\/body><\/html>"
  html: <html lang="en"><head><meta charset="utf-8"></head><body class="b">t</body></html>
  xml:  <?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<html xmlns="http://www.w3.org/1999/xhtml" lang="en"><head><meta charset="utf-8" /></head><body class="b">t</body></html>
"<frameset><frame><\/frameset>"
  html: <frameset><frame></frameset>
  xml:  <?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<frameset xmlns="http://www.w3.org/1999/xhtml"><frame /></frameset>
"<svg><g\/><\/svg>t"
  html: <svg><g></g></svg>t
  xml:  <?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<svg xmlns="http://www.w3.org/2000/svg"><g/></svg>t
"<template><td>a<\/td><\/template>"
  html: <template><td>a</td></template>
  xml:  <?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<template xmlns="http://www.w3.org/1999/xhtml"><td>a</td></template>
"  <p>lead<\/p>"
  html: <p>lead</p>
  xml:  <?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<p xmlns="http://www.w3.org/1999/xhtml">lead</p>
"<p>a<\/p>"
  => <p>a</p>
"\n<p>a<\/p>"
  warning: tree error unexpected-token-in-initial-mode in Entity, line: 2, column: 2
  => <p>a</p>
"<\/p>x"
  warning: tree error unexpected-closed-token-in-before-html-mode in Entity, line: 1, column: 3
  => x
