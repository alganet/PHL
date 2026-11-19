--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: NUL-only text before the body opens it, as any other text does
--DESCRIPTION--
A NUL is content to every insertion mode before the body and to both
after-body modes: their anything-else moves the token on, opening html, head
and body around it, and only the body (or a table) drops the NUL. So what
follows lands in the body. A text run of NULs alone also ends an open
<colgroup>.
--FILE--
<?php
$cases = ["\0<!--c-->", "<!doctype html>\0<!--c-->", "<html>\0<!--c-->", "<head>\0<!--c-->",
          "<head><noscript>\0<!--c-->", "<head></head>\0<!--c-->", "<head>\0<title>t</title>",
          "<html>\0\0<head a=b>", "\0 <html a=b>", "<body></body>\0<!--c-->",
          "<html></html>\0<!--c-->", "<body></body> \0 <!--c-->", "<html></html> \0 <!--c-->",
          "<head> \0 <!--c-->", "<table><colgroup>\0<!--c-->", "<table><colgroup>\0 <col>",
          "<body>\0<!--c-->", "<table>\0<!--c-->", "<select>\0<!--c-->", "<frameset>\0<!--c-->"];
foreach ($cases as $c) {
    $d = Dom\HTMLDocument::createFromString($c, LIBXML_NOERROR);
    echo json_encode($c), "\n  ", $d->saveHtml(), "\n";
}

--EXPECT--
"\u0000<!--c-->"
  <html><head></head><body><!--c--></body></html>
"<!doctype html>\u0000<!--c-->"
  <!DOCTYPE html><html><head></head><body><!--c--></body></html>
"<html>\u0000<!--c-->"
  <html><head></head><body><!--c--></body></html>
"<head>\u0000<!--c-->"
  <html><head></head><body><!--c--></body></html>
"<head><noscript>\u0000<!--c-->"
  <html><head><noscript></noscript></head><body><!--c--></body></html>
"<head><\/head>\u0000<!--c-->"
  <html><head></head><body><!--c--></body></html>
"<head>\u0000<title>t<\/title>"
  <html><head></head><body><title>t</title></body></html>
"<html>\u0000\u0000<head a=b>"
  <html><head></head><body></body></html>
"\u0000 <html a=b>"
  <html a="b"><head></head><body> </body></html>
"<body><\/body>\u0000<!--c-->"
  <html><head></head><body><!--c--></body></html>
"<html><\/html>\u0000<!--c-->"
  <html><head></head><body><!--c--></body></html>
"<body><\/body> \u0000 <!--c-->"
  <html><head></head><body>  <!--c--></body></html>
"<html><\/html> \u0000 <!--c-->"
  <html><head></head><body>  <!--c--></body></html>
"<head> \u0000 <!--c-->"
  <html><head> </head><body> <!--c--></body></html>
"<table><colgroup>\u0000<!--c-->"
  <html><head></head><body><table><colgroup></colgroup><!--c--></table></body></html>
"<table><colgroup>\u0000 <col>"
  <html><head></head><body><table><colgroup></colgroup> <colgroup><col></colgroup></table></body></html>
"<body>\u0000<!--c-->"
  <html><head></head><body><!--c--></body></html>
"<table>\u0000<!--c-->"
  <html><head></head><body><table><!--c--></table></body></html>
"<select>\u0000<!--c-->"
  <html><head></head><body><select><!--c--></select></body></html>
"<frameset>\u0000<!--c-->"
  <html><head></head><frameset><!--c--></frameset></html>
